#include "arisa32/names.h"
#include "arisa32/scene.h"
#include "arisa32/save_paths.h"
#include "arisa32/resource.h"
#include "arisa32/log_screen.h"
#include "arisa32/movie.h"
#include "arisa32/dc2pc_menu_transition.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { std::cerr << line << ": " << expression << '\n'; ++failures; }
}
#define CHECK(value) check(bool(value), #value, __LINE__)
void write_file(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!out) throw std::runtime_error("cannot create test fixture");
}
struct Script {
    std::vector<uint8_t> bytes{1,0,0,0,3,0,0,0,0,0,0xB6,0xAA,0};
    void word(uint16_t value) { bytes.push_back(uint8_t(value)); bytes.push_back(uint8_t(value >> 8)); }
    void camera(uint16_t scale) { bytes.push_back(0x9D); word(0); word(scale); word(uint16_t(-100)); word(300); }
    void text(const std::string& text, uint8_t op = 0x6B) { bytes.push_back(op); for (unsigned char ch : text) bytes.push_back(uint8_t(ch - 0x20)); bytes.push_back(0); }
    void words(uint8_t op, uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        bytes.push_back(op); word(a); word(b); word(c); word(d);
    }
    void string(uint8_t op, const std::string& value) {
        bytes.push_back(op); bytes.insert(bytes.end(), value.begin(), value.end()); bytes.push_back(0);
    }
    void slot(uint8_t index, const std::string& value) {
        bytes.push_back(0x3C); bytes.push_back(index); bytes.insert(bytes.end(), value.begin(), value.end()); bytes.push_back(0);
    }
};
// Tiny literal-only CRX fixture: RGB quadrants expose framing and stale layers
// without depending on proprietary assets or another image library.
void write_image(const fs::path& path, int width, int height, bool colored_rows = false) {
    std::vector<uint8_t> bytes{'C','R','X','G',0,0,0,0};
    auto word = [&](uint16_t value) { bytes.push_back(uint8_t(value)); bytes.push_back(uint8_t(value >> 8)); };
    word(uint16_t(width)); word(uint16_t(height)); word(1); word(0); word(0); word(0);
    const int stride = (width * 3 + 3) & ~3;
    std::vector<uint8_t> pixels(size_t(stride) * height, 0);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        const size_t at = size_t(y) * stride + x * 3;
        pixels[at] = uint8_t(y < height / 2 ? 40 : 240);
        pixels[at + 1] = colored_rows ? uint8_t(y / 2) : 50;
        pixels[at + 2] = uint8_t(x < width / 2 ? 240 : 40);
    }
    for (size_t i = 0; i < pixels.size(); i += 8) {
        bytes.push_back(255);
        bytes.insert(bytes.end(), pixels.begin() + i, pixels.begin() + std::min(i + 8, pixels.size()));
    }
    write_file(path, bytes);
}
void fixture_round_trip(const fs::path& root) {
    Script script;
    write_image(root / "GRP/BG/test.CRX", 64, 36);
    script.slot(1, "BG\\test"); script.string(0x49, "BG\\test");
    script.camera(100); script.text("FIRST\nLINE"); script.camera(160); script.text("SECOND"); script.camera(100); script.text("THIRD"); script.bytes.push_back(0);
    write_file(root / "MES/fixture.mes", script.bytes);
    std::vector<uint8_t> names(236, 0); names[0] = 7;
    write_file(root / "GRP/NAMES.DAT", names);
    dc4scene::SceneRunner scene(root.string());
    CHECK(scene.load_script((root / "MES/fixture.mes").string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "FIRST\nLINE");
    CHECK(scene.visible_text_length() == 9); CHECK(scene.camera_scale() == 1);
    scene.draw(-1); const auto normal_frame = scene.frame();
    CHECK(scene.advance_to_next_text()); CHECK(scene.camera_scale() == 1.6f);
    scene.draw(-1); const auto frame = scene.frame();
    CHECK(frame != normal_frame);
    scene.draw(-1); CHECK(scene.frame() == frame); // cached scene is identical
    const auto save = root / "saves/roundtrip.dc4sav";
    CHECK(scene.save_state(save.string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.camera_scale() == 1);
    scene.draw(-1); CHECK(scene.frame() == normal_frame);
    CHECK(scene.load_state(save.string())); CHECK(scene.current_line() == "SECOND"); CHECK(scene.camera_scale() == 1.6f);
    scene.draw(-1); CHECK(scene.frame() == frame);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "THIRD");
    // Truncation/corruption must not erase or advance the live scene.
    std::ifstream input(save, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    auto damaged = bytes; damaged.back() ^= 1;
    write_file(root / "saves/corrupt.dc4sav", damaged);
    CHECK(!scene.load_state((root / "saves/corrupt.dc4sav").string()));
    CHECK(scene.current_line() == "THIRD"); CHECK(scene.camera_scale() == 1);
    for (size_t length : {size_t(0), size_t(8), size_t(23), bytes.size() - 1}) {
        write_file(root / "saves/truncated.dc4sav", {bytes.begin(), bytes.begin() + length});
        CHECK(!scene.load_state((root / "saves/truncated.dc4sav").string())); CHECK(scene.current_line() == "THIRD");
    }
}
void dc4_sprite_priority_regressions(const fs::path& root) {
    const auto data=root/"sprite-priority";
    write_image(data/"GRP/BST/first.CRX",64,36);
    write_image(data/"GRP/BST/second.CRX",64,36);
    for (uint8_t version : {0xAA,0xAB}) {
        Script script; script.bytes[11]=version;
        script.words(0x8B,20,0,1,0);
        script.slot(4,"BST\\first"); script.slot(5,"BST\\first"); script.text("DEFAULT");
        script.words(0x8B,49,0,0,0x21); script.text("BEHIND");
        script.slot(5,"BST\\second"); script.text("REPLACED");
        script.words(0x8B,0,0,0,0x81); script.text("HIDDEN");
        script.slot(5,"BST\\second"); script.text("RESHOWN");
        script.words(0x8B,50,0,0,0x21); script.text("DEFAULT AGAIN");
        script.words(0x8B,65535,0,0,0x21); script.text("CLAMPED");
        script.bytes.push_back(0);
        write_file(data/"MES/priority.mes",script.bytes);
        dc4scene::SceneRunner scene(data.string());
        CHECK(scene.load_script((data/"MES/priority.mes").string()));
        CHECK(scene.advance_to_next_text()); scene.draw(-1);
        const auto front=scene.frame();
        CHECK(front[(10*1280+40)*4]==240);
        CHECK(scene.advance_to_next_text()); scene.draw(-1);
        const auto behind=scene.frame();
        CHECK(behind[(10*1280+40)*4]==40 && behind!=front);
        CHECK(scene.sprite(1).priority==49 && scene.sprite(0).priority==50);
        CHECK(scene.advance_to_next_text()); scene.draw(-1);
        CHECK(scene.frame()==behind && scene.sprite(1).priority==49);
        std::vector<uint8_t> saved;
        CHECK(scene.capture_state(&saved));
        CHECK(scene.advance_to_next_text() && !scene.sprite(1).visible);
        std::vector<uint8_t> hidden; CHECK(scene.capture_state(&hidden));
        CHECK(scene.advance_to_next_text()); scene.draw(-1); CHECK(scene.frame()==behind);
        CHECK(scene.advance_to_next_text()); scene.draw(-1); CHECK(scene.frame()==front);
        CHECK(scene.advance_to_next_text() && scene.sprite(1).priority==100);
        CHECK(scene.restore_state(saved)); scene.draw(-1);
        CHECK(scene.sprite(1).priority==49 && scene.frame()==behind);
        CHECK(scene.restore_state(hidden) && !scene.sprite(1).visible);
        CHECK(scene.advance_to_next_text()); scene.draw(-1); CHECK(scene.frame()==behind);

        Script native_script;
        native_script.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,version,0};
        native_script.words(0x8B,20,0,1,0);
        native_script.slot(4,"BST\\first");native_script.slot(5,"BST\\second");
        native_script.words(0x8B,49,0,0,0x21);
        native_script.bytes.insert(native_script.bytes.end(),{3,0,0});native_script.text("VISIBLE");
        native_script.words(0x8B,0,0,0,0x81);
        native_script.bytes.insert(native_script.bytes.end(),{3,1,0});native_script.text("HIDDEN");
        native_script.slot(5,"BST\\second");native_script.text("RESHOWN");
        native_script.bytes.push_back(0);
        write_file(data/"MES/priority-native.mes",native_script.bytes);
        CHECK(scene.load_script((data/"MES/priority-native.mes").string()));
        CHECK(scene.advance_to_next_text());
        std::vector<uint8_t> native;std::string error;
        CHECK(scene.capture_pc_save(&native,&error));
        CHECK(native.size()==0x56FE4 && native[0x18E20+20*960+0x380]==49);
        CHECK(scene.restore_pc_save(native,&error));scene.draw(-1);
        CHECK(scene.sprite(1).priority==49 && scene.frame()==behind);
        CHECK(scene.advance_to_next_text() && !scene.sprite(1).visible);
        CHECK(scene.capture_pc_save(&native,&error));
        CHECK(scene.restore_pc_save(native,&error));
        CHECK(!scene.sprite(1).visible && scene.sprite(1).priority==49);
        CHECK(scene.advance_to_next_text());scene.draw(-1);CHECK(scene.frame()==behind);
    }
}
void dc4_implicit_sprite_pivot_regressions(const fs::path& root) {
    const auto data = root / "implicit-pivot";
    write_image(data / "GRP/BST/loose.CRX", 64, 36);
    for (const auto version : {uint16_t(0xAAB6), uint16_t(0xABB6)}) {
        Script main; main.bytes[11] = uint8_t(version >> 8); main.text("MAIN");
        write_file(data / "MES/main.mes", main.bytes);
        write_file(data / "MES/dc4_start.mes", main.bytes);
        for (int axis = 0; axis < 4; ++axis) {
            const int x = axis & 1 ? 10 : 0, y = axis & 2 ? 12 : 0;
            Script script; script.bytes[11] = uint8_t(version >> 8);
            script.words(0x8B, 300, 200, 0, 0);
            script.words(0x8B, 50, uint16_t(x), uint16_t(y), 16);
            script.slot(4, "BST\\loose"); script.text("FIRST");
            script.words(0x9D, 0, 200, 0, 0); script.text("ZOOM");
            script.words(0x8B, 100, uint16_t(x), uint16_t(y), 16);
            script.words(0x9D, 0, 100, 0, 0); script.text("UNIT");
            write_file(data / "MES/pivot.mes", script.bytes);
            dc4scene::SceneRunner scene(data.string());
            CHECK(scene.load_script((data / "MES/pivot.mes").string()));
            CHECK(scene.advance_to_next_text()); scene.set_message_visible(false); scene.draw(-1);
            const int left = x ? 305 : 316, top = y ? 206 : 209;
            auto has_pixel = [&](int px, int py) { return scene.frame()[(size_t(py) * 1280 + px) * 4] != 0; };
            CHECK(has_pixel(left, top)); CHECK(!has_pixel(left - 1, top)); CHECK(!has_pixel(left, top - 1));
            CHECK(scene.sprite(0).x == x && scene.sprite(0).y == y);
            CHECK(scene.advance_to_next_text()); scene.draw(-1);
            CHECK(has_pixel(left * 2 - 512, top * 2 - 288));
            CHECK(!has_pixel(left * 2 - 513, top * 2 - 288));
            const auto zoom = scene.frame();
            fs::create_directories(data / "saves");
            CHECK(scene.save_state((data / "saves/pivot.dc4sav").string()));
            CHECK(scene.advance_to_next_text()); scene.draw(-1);
            CHECK(has_pixel(300, 200)); CHECK(!has_pixel(299, 200));
            CHECK(scene.load_state((data / "saves/pivot.dc4sav").string())); scene.draw(-1);
            CHECK(scene.frame() == zoom);
            CHECK(scene.sprite(0).x == x && scene.sprite(0).y == y);
        }
    }
}
void dc4_cutin_visibility_regressions(const fs::path& root) {
    const auto data = root / "cutin-visibility";
    write_image(data / "GRP/BST/cut.CRX", 64, 36);
    for (const auto version : {uint16_t(0xAAB6), uint16_t(0xABB6)}) {
        Script script; script.bytes[11] = uint8_t(version >> 8);
        auto effect = [&](uint8_t value, const std::string& parameter) {
            script.bytes.push_back(0x40); script.bytes.push_back(value);
            script.bytes.insert(script.bytes.end(), parameter.begin(), parameter.end());
            script.bytes.push_back(0);
        };
        script.slot(25, "BST\\cut"); effect(0, "."); effect(1, "-n"); script.text("WATCH");
        effect(0, "-n"); script.text("HIDDEN");
        effect(1, "-n"); script.text("RESTORED");
        script.words(0x8C, 0, 3, 0, 128); script.text("DISMISS");
        script.slot(25, "BST\\cut"); effect(1, "-n"); script.text("REUSED");
        script.slot(26, "BST\\cut"); effect(0, "-n"); script.text("OTHER_SLOT");
        effect(1, "-n"); script.text("SHOW_PRIMARY");
        effect(0, "-"); script.text("REMOVE_PRIMARY");
        write_file(data / "MES/main.mes", script.bytes);
        write_file(data / "MES/dc4_start.mes", script.bytes);
        dc4scene::SceneRunner scene(data.string()); scene.set_animation_enabled(true);
        CHECK(scene.load_script((data / "MES/main.mes").string()));
        CHECK(scene.advance_to_next_text()); scene.set_message_visible(false); scene.draw(-1);
        CHECK(scene.sprite(12).visible);
        CHECK(scene.frame()[0] > 0); const auto visible = scene.frame();
        CHECK(scene.advance_to_next_text()); scene.draw(-1);
        CHECK(!scene.sprite(12).visible); CHECK(scene.frame()[0] == 0);
        CHECK(scene.advance_to_next_text()); scene.draw(-1); CHECK(scene.frame() == visible);
        std::vector<uint8_t> snapshot; CHECK(scene.capture_state(&snapshot));
        CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(12).fade.active());
        scene.update(150); CHECK(scene.sprite(12).alpha > 0 && scene.sprite(12).alpha < 255);
        scene.update(150); CHECK(!scene.sprite(12).visible);
        scene.finish_animations(); CHECK(!scene.sprite(12).visible);
        CHECK(scene.restore_state(snapshot)); scene.draw(-1); CHECK(scene.frame() == visible);
        CHECK(scene.advance_to_next_text()); scene.finish_animations();
        CHECK(scene.advance_to_next_text()); scene.draw(-1);
        CHECK(scene.sprite(12).visible && scene.sprite(12).alpha == 255); CHECK(scene.frame() == visible);
        CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(12).visible && scene.sprite(13).visible);
        CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(12).visible && scene.sprite(13).visible);
        CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(12).visible && scene.sprite(13).visible);
    }
}
void graphics_and_text_regressions(const fs::path& root) {
    // A small off-centre character exposes the native placement model: the
    // 0x8B place stores the zoom anchor (tgt) and the mode-0 op the current
    // position (cur); the canvas centre lands at cur + tgt*(1-s) + frame*s.
    write_image(root / "GRP/BST/sprite.CRX", 64, 36);
    Script script;
    script.slot(4, "BST\\sprite"); script.words(0x8B, 100, 640, 360, 16);
    script.words(0x8B, 640, 360, 0, 0);
    script.text("SPRITE"); script.camera(160); script.text("ZOOM");
    script.slot(4, "-"); script.text("HIDDEN");
    script.slot(4, "--"); script.text("REUSED");
    script.string(0x49, ":n"); script.slot(1, "BG\\test");
    script.string(0x49, "BG\\test"); script.text("COMMIT");
    script.string(0x49, ":r"); script.slot(1, "BG\\test");
    script.slot(4, "--"); script.string(0x49, "BG\\test"); script.text("QUEUED");
    // 0x80 explicitly hides the retained sprite.
    script.words(0x8B, 0, 0, 0, 128); script.text("OPCODE_HIDE");
    script.slot(4, "--"); script.words(0x8B, 100, uint16_t(-10), 360, 16); script.text("SIGNED");
    script.bytes.push_back(0);
    write_file(root / "MES/graphics.mes", script.bytes);
    dc4scene::SceneRunner scene(root.string()); scene.set_message_visible(false);
    CHECK(scene.load_script((root / "MES/graphics.mes").string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).visible);
    scene.draw(-1);
    // cur(640,360) + tgt(640,360)*(1-1) + frame(32,18)*1 -> TL (640,360).
    CHECK(scene.frame()[(size_t(360) * 1280 + 640) * 4] > 200);
    CHECK(scene.frame()[(size_t(360) * 1280 + 639) * 4] == 0);
    CHECK(scene.advance_to_next_text()); CHECK(scene.camera_scale() == 1.6f);
    scene.draw(-1);
    // Background pivot412,588 -> character pivot432,528. The native affine
    // composition moves the sprite's top-left 640,360 to 765,259 at scale1.6.
    CHECK(scene.frame()[(size_t(259) * 1280 + 765) * 4] > 200);
    CHECK(scene.frame()[(size_t(259) * 1280 + 764) * 4] == 0);
    const auto zoom = scene.frame();
    CHECK(scene.save_state((root / "saves/sprite.dc4sav").string()));
    CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(0).visible);
    CHECK(scene.load_state((root / "saves/sprite.dc4sav").string())); scene.draw(-1);
    CHECK(scene.frame() == zoom);
    CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(0).visible);
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).visible);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "COMMIT");
    CHECK(scene.sprite(0).visible); CHECK(scene.camera_scale() == 1.6f); // :n preserves the retained sprite
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).visible); CHECK(scene.camera_scale() == 1);
    CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(0).visible);
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).x == -10);

#ifdef _WIN32
    dc4scene::FontRenderer font;
    CHECK(font.load("C:/Windows/Fonts/msgothic.ttc", 0, 22));
    Script text;
    text.text("@b1@t20@w1@bt1@d1HELLO");
    text.text("@crA@cgB@cbC@c2D@cwE");
    text.text("@lAAAA@zB@mC");
    text.text("@wA@mB"); text.bytes.push_back(0);
    write_file(root / "MES/richtext.mes", text.bytes);
    dc4scene::SceneRunner rich(root.string()); rich.set_font(&font);
    CHECK(rich.load_script((root / "MES/richtext.mes").string()));
    CHECK(rich.advance_to_next_text()); CHECK(rich.visible_text() == u"HELLO"); CHECK(rich.visible_text_length() == 5);
    CHECK(rich.advance_to_next_text()); CHECK(rich.visible_text() == u"ABCDE"); rich.draw(-1);
    const auto colours = rich.frame();
    bool red = false, green = false, blue = false, palette_red = false, white = false;
    for (int y = 560; y < 600; ++y) for (int x = 283; x < 338; ++x) {
        const size_t at = (size_t(y) * 1280 + x) * 4;
        const auto r = colours[at], g = colours[at + 1], b = colours[at + 2];
        if (x < 294 && r > 180 && g < 20 && b < 20) red = true;
        if (x >= 294 && x < 305 && g > 180 && r < 20 && b < 20) green = true;
        if (x >= 305 && x < 316 && b > 180 && r < 20 && g < 20) blue = true;
        if (x >= 316 && x < 327 && r > 180 && g < 20 && b < 20) palette_red = true;
        if (x >= 327 && r > 180 && g > 180 && b > 180) white = true;
    }
    CHECK(red && green && blue && palette_red && white);
    // Reveal counts printed characters only; hidden commands take no time.
    rich.draw(1);
    CHECK(rich.frame()[(size_t(582) * 1280 + 310) * 4 + 2] == 0);
    CHECK(rich.advance_to_next_text()); rich.draw(-1);
    bool large = false, beyond_default_width = false;
    for (int y = 560; y < 596; ++y) for (int x = 283; x < 365; ++x) {
        const auto r = rich.frame()[(size_t(y) * 1280 + x) * 4];
        if (y < 576 && r > 180) large = true;
        if (x > 339 && r > 180) beyond_default_width = true;
    }
    CHECK(large && beyond_default_width);
    CHECK(rich.advance_to_next_text()); CHECK(rich.visible_text() == u"AB"); rich.draw(-1);
    bool wide = false;
    for (int y = 570; y < 596; ++y) for (int x = 305; x < 327; ++x)
        if (rich.frame()[(size_t(y) * 1280 + x) * 4] > 180) wide = true;
    CHECK(wide);
#endif
}
void animation_regressions(const fs::path& root) {
    Script script;
    script.slot(1, "BG\\test"); script.string(0x49, "BG\\test");
    script.text("INITIAL");
    script.words(0x99, 5, 0, 0, 0); script.words(0x9D, 1, 160, uint16_t(-100), 300); script.text("ANIMATED");
    script.words(0x9D, 0, 130, 0, 0); script.text("IMMEDIATE");
    script.words(0x99, 0, 0, 0, 0); script.words(0x9D, 1, 180, 0, 0); script.text("ZERO_DURATION");
    script.words(0x99, 1, 0, 0, 0);
    script.words(0x9D, 1, 140, 40, 20); script.words(0x9D, 1, 120, 80, 40); script.text("QUEUED");
    script.words(0x99, 5, 0, 0, 0); script.words(0x9D, 1, 150, 0, 0); script.text("RETURN_TEST");
    script.words(0x9D, 1, 100, 200, 300); script.text("RETURN"); script.bytes.push_back(0);
    write_file(root / "MES/animation.mes", script.bytes);
    dc4scene::SceneRunner scene(root.string()); scene.set_message_visible(false);
    scene.set_animation_enabled(true);
    CHECK(scene.load_script((root / "MES/animation.mes").string()));
    CHECK(scene.advance_to_next_text()); scene.draw(-1); const auto initial = scene.frame();
    CHECK(scene.advance_to_next_text()); CHECK(scene.animating()); CHECK(scene.camera_scale() == 1);
    scene.update(500); CHECK(std::abs(scene.camera_scale() - 1.3f) < 0.0001f);
    scene.draw(-1); const auto midway = scene.frame(); CHECK(midway != initial);
    CHECK(scene.save_state((root / "saves/animation.dc4sav").string()));
    scene.update(500); CHECK(!scene.animating()); CHECK(scene.camera_scale() == 1.6f);
    scene.draw(-1); const auto target = scene.frame(); CHECK(target != midway);
    CHECK(scene.load_state((root / "saves/animation.dc4sav").string()));
    CHECK(scene.animating()); CHECK(std::abs(scene.camera_scale() - 1.3f) < 0.0001f);
    scene.draw(-1); CHECK(scene.frame() == midway);
    scene.update(500); scene.draw(-1); CHECK(scene.frame() == target); CHECK(!scene.animating());
    CHECK(scene.advance_to_next_text()); CHECK(!scene.animating()); CHECK(scene.camera_scale() == 1.3f);
    CHECK(scene.advance_to_next_text()); CHECK(!scene.animating()); CHECK(scene.camera_scale() == 1.8f);
    CHECK(scene.advance_to_next_text()); CHECK(scene.animating());
    scene.update(300); CHECK(std::abs(scene.camera_scale() - 1.3f) < 0.0001f); CHECK(scene.animating());
    CHECK(scene.save_state((root / "saves/queued.dc4sav").string()));
    scene.update(100); CHECK(scene.camera_scale() == 1.2f); CHECK(!scene.animating());
    CHECK(scene.load_state((root / "saves/queued.dc4sav").string()));
    scene.update(100); CHECK(scene.camera_scale() == 1.2f); CHECK(!scene.animating());
    CHECK(scene.advance_to_next_text()); scene.finish_animations(); CHECK(scene.camera_scale() == 1.5f);
    CHECK(scene.advance_to_next_text()); scene.update(1000); CHECK(scene.camera_scale() == 1); CHECK(!scene.animating());
    scene.draw(-1); CHECK(scene.frame() == initial);
    // Headless callers settle animated effects, including loaded in-flight saves.
    dc4scene::SceneRunner headless(root.string()); headless.set_message_visible(false);
    CHECK(headless.load_state((root / "saves/animation.dc4sav").string()));
    CHECK(!headless.animating()); CHECK(headless.camera_scale() == 1.6f);
    headless.draw(-1); CHECK(headless.frame() == target);
    // Opting out settles immediately; a later advance cannot retain stale work.
    CHECK(scene.load_state((root / "saves/animation.dc4sav").string()));
    scene.set_animation_enabled(false); CHECK(!scene.animating()); CHECK(scene.camera_scale() == 1.6f);
}
void memory_snapshot_regressions(const fs::path& root) {
    Script script;
    script.slot(1, "BG\\test"); script.string(0x49, "BG\\test");
    script.camera(140); script.text("CAPTURED");
    script.camera(180); script.text("LIVE"); script.bytes.push_back(0);
    write_file(root / "MES/memory.mes", script.bytes);
    dc4scene::SceneRunner scene(root.string()); scene.set_message_visible(false);
    CHECK(scene.load_script((root / "MES/memory.mes").string())); CHECK(scene.advance_to_next_text());
    scene.draw(-1); const auto captured_frame = scene.frame();
    std::vector<uint8_t> snapshot; std::string error = "old error";
    CHECK(scene.capture_state(&snapshot, &error)); CHECK(error.empty()); CHECK(snapshot.size() > 24);
    CHECK(scene.advance_to_next_text()); scene.draw(-1); const auto live_frame = scene.frame();
    CHECK(live_frame != captured_frame); CHECK(scene.current_line() == "LIVE");
    std::vector<uint8_t> live; CHECK(scene.capture_state(&live, &error));
    const auto unchanged_after_failure = [&](const std::vector<uint8_t>& broken) {
        CHECK(!scene.restore_state(broken, &error)); CHECK(!error.empty());
        CHECK(scene.current_line() == "LIVE"); CHECK(scene.camera_scale() == 1.8f);
        scene.draw(-1); CHECK(scene.frame() == live_frame);
        std::vector<uint8_t> after; CHECK(scene.capture_state(&after)); CHECK(after == live);
    };
    unchanged_after_failure({});
    auto corrupt = snapshot; corrupt.back() ^= 1; unchanged_after_failure(corrupt);
    // Recompute the envelope so these corruptions exercise late parser checks,
    // after the candidate runner has already reloaded scripts and images.
    const auto reseal = [](std::vector<uint8_t>& bytes) {
        const uint32_t length = uint32_t(bytes.size() - 24);
        for (int i = 0; i < 4; ++i) bytes[12 + i] = uint8_t(length >> (i * 8));
        uint64_t hash = 14695981039346656037ull;
        for (size_t i = 24; i < bytes.size(); ++i) { hash ^= bytes[i]; hash *= 1099511628211ull; }
        for (int i = 0; i < 8; ++i) bytes[16 + i] = uint8_t(hash >> (i * 8));
    };
    auto invalid_flag = snapshot; invalid_flag[invalid_flag.size() - 5] = 2; reseal(invalid_flag);
    unchanged_after_failure(invalid_flag);
    auto oversized_chat = snapshot; oversized_chat[oversized_chat.size() - 4] = 201; reseal(oversized_chat);
    unchanged_after_failure(oversized_chat);
    auto trailing_data = snapshot; trailing_data.push_back(1); reseal(trailing_data);
    unchanged_after_failure(trailing_data);
    // A save from another revision of the same-named script must also fail
    // without affecting the currently running instance and its resources.
    auto revised = script.bytes; revised[revised.size() - 3] ^= 1;
    write_file(root / "MES/memory.mes", revised);
    unchanged_after_failure(snapshot);
    write_file(root / "MES/memory.mes", script.bytes);
    // v4 predates the sixteen expression strings added in v5. Its empty
    // COMU footer remains intact, and old saves must reproduce the same frame.
    auto legacy = snapshot;
    CHECK(legacy[8] == 5);
    legacy.erase(legacy.end() - 69, legacy.end() - 5);
    legacy[8] = 4; reseal(legacy);
    CHECK(scene.restore_state(legacy, &error)); CHECK(error.empty());
    CHECK(scene.current_line() == "CAPTURED");
    scene.draw(-1); CHECK(scene.frame() == captured_frame);
    CHECK(scene.restore_state(snapshot, &error)); CHECK(error.empty()); CHECK(scene.current_line() == "CAPTURED");
    CHECK(scene.camera_scale() == 1.4f); scene.draw(-1); CHECK(scene.frame() == captured_frame);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "LIVE");
    CHECK(!scene.capture_state(nullptr, &error)); CHECK(!error.empty()); CHECK(scene.current_line() == "LIVE");
    // An uninitialized runner cannot overwrite an existing caller snapshot.
    dc4scene::SceneRunner empty(root.string()); std::vector<uint8_t> sentinel{1,2,3};
    CHECK(!empty.capture_state(&sentinel, &error)); CHECK(sentinel == std::vector<uint8_t>({1,2,3}));
}
void font_regression() {
#ifdef _WIN32
    dc4scene::FontRenderer font;
    if (!font.load("C:/Windows/Fonts/msgothic.ttc", 0, 22)) { std::cout << "MS Gothic unavailable; GDI test skipped\n"; return; }
    std::vector<uint8_t> blank(256 * 64 * 4, 0);
    font.rasterize_line(u" \u3000 ", 2, 30, &blank, 256, 64, 22);
    CHECK(std::all_of(blank.begin(), blank.end(), [](uint8_t b) { return b == 0; }));
    font.rasterize_line(u"\u3000A\u732b", 2, 30, &blank, 256, 64, 22);
    size_t whites = 0;
    for (size_t i = 0; i < blank.size(); i += 4) if (blank[i] > 220 && blank[i + 3] > 200) ++whites;
    CHECK(whites > 20);
#endif
}
void dialogue_size_regressions(const fs::path& root) {
    const fs::path font_path = ARISA32_TEST_FONT_PATH;
    dc4scene::FontRenderer font;
    if (!font.load(font_path.string(), 0, 22))
        throw std::runtime_error("cannot load dialogue regression font: " + font_path.string());
    for (const auto name : {"dc4", "dc4ph"}) {
        const auto data = root / name;
        Script script; script.bytes[11] = std::string(name) == "dc4ph" ? 0xAB : 0xAA;
        script.text("Dialogue size and wrapping sample. Dialogue size and wrapping sample.");
        script.bytes.push_back(0);
        write_file(data / "MES/main.mes", script.bytes);
        dc4scene::SceneRunner scene(data.string()); scene.set_font(&font);
        CHECK(scene.load_script((data / "MES/main.mes").string()));
        CHECK(scene.advance_to_next_text());
        for (bool latin : {false, true}) {
            scene.set_latin_mode(latin);
            scene.set_dialogue_font_size(22); scene.draw(-1); const auto large = scene.frame();
            auto previous = large;
            for (int size = 21; size >= 18; --size) {
                scene.set_dialogue_font_size(size); scene.draw(-1);
                CHECK(scene.frame() != previous); previous = scene.frame();
            }
            std::vector<uint8_t> saved;
            CHECK(scene.capture_state(&saved));
            scene.set_dialogue_font_size(1); scene.draw(-1); CHECK(scene.frame() == previous);
            scene.set_dialogue_font_size(90); scene.draw(-1); CHECK(scene.frame() == large);
            CHECK(scene.restore_state(saved)); scene.draw(-1); CHECK(scene.frame() == large);
            scene.set_dialogue_font_size(18); scene.draw(-1); CHECK(scene.frame() == previous);
            CHECK(scene.load_script((data / "MES/main.mes").string()));
            CHECK(scene.advance_to_next_text()); scene.draw(-1); CHECK(scene.frame() == previous);
        }
    }
}
void game_round_trip(const fs::path& data, const fs::path& root) {
    dc4scene::FontRenderer font;
    CHECK(font.load("C:/Windows/Fonts/msgothic.ttc", 0, 22));
    dc4scene::SceneRunner scene(data.string()); scene.set_font(&font);
    CHECK(scene.load_sheets((data / "MES/start.mes").string()));
    CHECK(scene.load_ui_script((data / "MES/win_size.mes").string()));
    CHECK(scene.load_script((data / "MES/dc4_kyo20190204a1.mes").string()));
    for (int i = 0; i < 24; ++i) CHECK(scene.advance_to_next_text());
    CHECK(scene.camera_scale() == 1.4f);
    CHECK(scene.advance_to_next_text()); CHECK(scene.camera_scale() == 1.6f);
    CHECK(scene.visible_text().find(u"\u732b") != std::u16string::npos);
    scene.set_wait_marker(true); scene.draw(-1); const auto frame = scene.frame();
    CHECK(scene.save_state((root / "reference.dc4sav").string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.camera_scale() == 1.0f);
    const auto next_line = scene.current_line();
    CHECK(scene.load_state((root / "reference.dc4sav").string())); scene.draw(-1);
    CHECK(scene.frame() == frame); CHECK(scene.camera_scale() == 1.6f);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == next_line);
    int lines = 0;
    while (lines++ < 40 && scene.advance_to_next_text()) { if (scene.speaker().size() && lines > 20) break; }
    CHECK(scene.last_error().empty()); CHECK(!scene.scene_ended());

    dc4scene::SceneRunner choice(data.string()); choice.set_font(&font);
    CHECK(choice.load_sheets((data / "MES/start.mes").string()));
    CHECK(choice.load_script((data / "MES/dc4_dc99990101a.mes").string()));
    lines = 0; while (lines++ < 200 && choice.advance_to_next_text()) {}
    CHECK(choice.waiting_for_choice()); CHECK(choice.choices().size() == 2);
    choice.draw(-1); const auto choice_frame = choice.frame();
    CHECK(choice.save_state((root / "choice.dc4sav").string()));
    CHECK(choice.choose(0)); CHECK(choice.advance_to_next_text()); const auto branch1 = choice.current_line();
    CHECK(choice.load_state((root / "choice.dc4sav").string())); CHECK(choice.waiting_for_choice());
    choice.draw(-1); CHECK(choice.frame() == choice_frame);
    CHECK(choice.choose(1)); CHECK(choice.advance_to_next_text()); CHECK(choice.current_line() != branch1);
}
}
void chip_regressions(const fs::path& root) {
    // 0x3C slot 19 registers a chip sheet under the raw slot id (it must not
    // render as a full-screen layer); 0x7A + 0x77 blits one chip top-left
    // anchored at 1:1; a background commit clears the retained chips.
    write_image(root / "GRP/SYSTEM/chip.CRX", 40, 30);
    write_image(root / "GRP/BG/after.CRX", 64, 36);
    Script script;
    script.slot(19, "SYSTEM\\chip");
    script.text("NOSHEET");
    script.words(0x7A, 100, 400, 0, 0);
    script.words(0x77, 20, 10, 19, 1);
    script.text("CHIP");
    script.slot(1, "BG\\after"); script.string(0x49, "BG\\after");
    script.text("CLEARED");
    script.bytes.push_back(0);
    write_file(root / "MES/chips.mes", script.bytes);
    dc4scene::SceneRunner scene(root.string()); scene.set_message_visible(false);
    CHECK(scene.load_script((root / "MES/chips.mes").string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "NOSHEET");
    scene.draw(-1);
    const uint8_t* bare = &scene.frame()[(size_t(600) * 1280 + 1100) * 4];
    CHECK(bare[0] == 0 && bare[1] == 0 && bare[2] == 0);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "CHIP");
    scene.draw(-1);
    // The 24bpp fixture decodes BGR, so the sheet's top-left quadrant reads
    // (240,50,40) here.
    const uint8_t* chip = &scene.frame()[(size_t(405) * 1280 + 105) * 4];
    CHECK(chip[0] == 240 && chip[1] == 50 && chip[2] == 40);
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "CLEARED");
    scene.draw(-1);
    const uint8_t* cleared = &scene.frame()[(size_t(405) * 1280 + 105) * 4];
    CHECK(cleared[0] == 240 && cleared[1] == 50 && cleared[2] == 240);
}
void dc2pc_dialogue_regressions(const fs::path& root) {
    struct ClassicScript {
        std::vector<uint8_t> bytes{1,0,0,0,2,0,0,0,0x69,0x99};
        void text(uint8_t op, const std::string& value) {
            bytes.push_back(op);
            for (unsigned char ch : value) bytes.push_back(uint8_t(ch - 0x20));
            bytes.push_back(0);
        }
        void string(uint8_t op, const std::string& value) {
            bytes.push_back(op);
            if (op == 0x2E) bytes.push_back(0);
            bytes.insert(bytes.end(), value.begin(), value.end()); bytes.push_back(0);
        }
        void sprite(uint8_t op, uint8_t index, const std::string& value) {
            bytes.push_back(op); bytes.push_back(index);
            bytes.insert(bytes.end(), value.begin(), value.end()); bytes.push_back(0);
        }
        void words(uint8_t op, uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
            bytes.push_back(op);
            for (uint16_t value : {a,b,c,d}) {
                bytes.push_back(uint8_t(value)); bytes.push_back(uint8_t(value >> 8));
            }
        }
    };
    const fs::path data = root / "dc2pc";
    ClassicScript ui;
    write_file(data / "MES/start.mes", ui.bytes);
    ClassicScript first;
    first.text(0x4B, "Otome"); first.text(0x4C, "FIRST");
    first.text(0x4C, "NARRATION");
    first.text(0x4B, "Yume"); first.text(0x4C, "THIRD");
    first.string(0x2E, "second");
    write_file(data / "MES/first.mes", first.bytes);
    ClassicScript second;
    second.text(0x4B, "OtomeYume"); second.text(0x4C, "FOURTH");
    write_file(data / "MES/second.mes", second.bytes);
    dc4scene::SceneRunner scene(data.string());
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    CHECK(scene.load_script((data / "MES/first.mes").string()));
    CHECK(scene.advance_to_next_text());
    CHECK(scene.speaker() == "Otome" && scene.current_line() == "FIRST");
    CHECK(!scene.browse_dialogue(-1)); CHECK(!scene.browse_dialogue(1));
    CHECK(scene.advance_to_next_text());
    CHECK(scene.speaker().empty() && scene.current_line() == "NARRATION");
    CHECK(scene.advance_to_next_text());
    CHECK(scene.speaker() == "Yume" && scene.current_line() == "THIRD");
    std::vector<uint8_t> live;
    CHECK(scene.capture_state(&live));
    auto snapshot = [&]() { std::vector<uint8_t> bytes; CHECK(scene.capture_state(&bytes)); return bytes; };
    CHECK(scene.browse_dialogue(-1));
    CHECK(scene.displayed_line() == "NARRATION" && scene.displayed_speaker().empty());
    CHECK(scene.browse_dialogue(-1));
    CHECK(scene.displayed_line() == "FIRST" && scene.displayed_speaker() == "Otome");
    CHECK(!scene.browse_dialogue(-1)); CHECK(!scene.advance_to_next_text());
    scene.update(1000);
    CHECK(snapshot() == live);
    CHECK(scene.current_line() == "THIRD" && scene.speaker() == "Yume");
    CHECK(scene.browse_dialogue(1)); CHECK(scene.browse_dialogue(1));
    CHECK(!scene.reviewing_dialogue()); CHECK(!scene.browse_dialogue(1));
    CHECK(scene.browse_dialogue(-1)); scene.return_to_dialogue();
    CHECK(!scene.reviewing_dialogue()); CHECK(snapshot() == live);
    CHECK(scene.advance_to_next_text());
    CHECK(scene.script_name() == "second.mes" && scene.current_line() == "FOURTH");
    CHECK(scene.browse_dialogue(-1)); CHECK(scene.displayed_line() == "THIRD");
    std::string error;
    CHECK(!scene.restore_state({1,2,3}, &error));
    CHECK(scene.reviewing_dialogue() && scene.displayed_line() == "THIRD");
    CHECK(scene.restore_state(live, &error));
    CHECK(scene.current_line() == "THIRD" && scene.speaker() == "Yume");
    CHECK(!scene.reviewing_dialogue()); CHECK(!scene.browse_dialogue(-1));
    CHECK(scene.advance_to_next_text()); CHECK(scene.browse_dialogue(-1));
    CHECK(scene.displayed_line() == "THIRD");
    CHECK(scene.load_script((data / "MES/first.mes").string()));
    CHECK(!scene.reviewing_dialogue()); CHECK(!scene.browse_dialogue(-1));
    CHECK(scene.advance_to_next_text()); CHECK(!scene.browse_dialogue(-1));
    ClassicScript choice;
    choice.text(0x4C, "QUESTION");
    choice.bytes.insert(choice.bytes.end(), {0x08,1,0});
    for (const auto& entry : {std::pair<const char*,const char*>{"01","FIRSTOPTION"}, {"02","SECONDOPTION"}, {"03","THIRDOPTION"}}) {
        choice.string(0x44, entry.first); choice.text(0x4D, entry.second);
    }
    choice.bytes.insert(choice.bytes.end(), {0x09,0,0});
    for (const auto& entry : {std::pair<const char*,const char*>{"01","FIRSTBRANCH"}, {"02","SECONDBRANCH"}, {"03","THIRDBRANCH"}}) {
        choice.string(0x35, entry.first); choice.text(0x4C, entry.second);
    }
    write_file(data / "MES/choice.mes", choice.bytes);
    CHECK(scene.load_script((data / "MES/choice.mes").string()));
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "QUESTION");
    CHECK(!scene.advance_to_next_text()); CHECK(scene.waiting_for_choice());
    CHECK(scene.current_line() == "QUESTION" && scene.choices().size() == 3);
    CHECK(scene.choices()[2].text == "THIRDOPTION");
    CHECK(scene.choice_at(450,260) == 0); CHECK(scene.choice_at(450,325) == 1);
    CHECK(scene.choice_at(450,390) == 2); CHECK(scene.choice_at(450,550) == -1);
    CHECK(scene.choice_at(450,295) == -1); CHECK(!scene.choose(3));
    const auto pending = snapshot();
    CHECK(scene.choose(2)); CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == "THIRDBRANCH");
    CHECK(scene.restore_state(pending, &error)); CHECK(scene.waiting_for_choice());
    CHECK(scene.current_line() == "QUESTION" && scene.choices()[0].text == "FIRSTOPTION");
    CHECK(scene.choose(0)); CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "FIRSTBRANCH");

    write_image(data / "GRP/BST/body.CRX", 32, 24);
    write_image(data / "GRP/BST/face.CRX", 8, 8);
    // A partial face is registered at (4,4), inside the full body canvas.
    std::ifstream face_file(data / "GRP/BST/face.CRX", std::ios::binary);
    std::vector<uint8_t> face_bytes((std::istreambuf_iterator<char>(face_file)), {});
    face_file.close(); face_bytes[4] = face_bytes[6] = 4;
    write_file(data / "GRP/BST/face.CRX", face_bytes);
    write_image(data / "GRP/BG/room.CRX", 64, 36);
    ClassicScript sprites;
    sprites.string(0x30, "bg\\room");
    for (uint8_t i = 0; i < 3; ++i) {
        sprites.words(0x65, 150, 10, 20, 16+i);
        sprites.words(0x64, uint16_t(-40+i*80), 12, i, 0);
        sprites.sprite(0x2B, i, i == 2 ? "bst\\body@" : "bst\\body");
    }
    sprites.text(0x4C, "BODIES");
    sprites.sprite(0x2C, 0, "bst\\face"); sprites.text(0x4C, "FACE");
    sprites.words(0x65, uint16_t(-125), 27, 0, 1);
    sprites.words(0x65, 175, 10, 20, 17);
    sprites.sprite(0x2C, 0, "-"); sprites.text(0x4C, "RESTOREDBODY");
    sprites.sprite(0x2B, 0, "-"); sprites.text(0x4C, "HIDEBODY");
    sprites.words(0x64, 0, 0, 255, 0); sprites.text(0x4C, "SWAPPED");
    sprites.sprite(0x2B, 4, "bst\\body");
    sprites.string(0x30, "bg\\room"); sprites.text(0x4C, "NEWROOM");
    write_file(data / "MES/sprites.mes", sprites.bytes);
    CHECK(scene.load_script((data / "MES/sprites.mes").string()));
    CHECK(scene.advance_to_next_text());
    for (size_t i=0;i<3;++i) {
        CHECK(scene.sprite(i).visible && scene.sprite(i).img.valid());
        CHECK(scene.sprite(i).scale == 1); // raw64 resets a previous zoom
        CHECK(scene.sprite(i).cur_x == -40+int(i)*80);
    }
    const auto clean = scene.sprite(0).img.rgba;
    CHECK(scene.sprite(2).img.rgba[0] == clean[0]*3/4);
    CHECK(scene.sprite(2).img.rgba[2] == clean[2]*3/4+16);
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).image == "bst\\body");
    CHECK(scene.sprite(0).expression == "bst\\face");
    CHECK(scene.sprite(0).img.w == 32 && scene.sprite(0).img.h == 24);
    const auto composited = scene.sprite(0).img.rgba;
    CHECK(composited[0] == clean[0]);
    const size_t inside = (10*32+10)*4;
    CHECK(composited[inside] != clean[inside]);
    const auto expression_save = snapshot();
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).visible && scene.sprite(0).expression.empty());
    CHECK(scene.sprite(0).img.rgba == clean);
    CHECK(scene.sprite(1).cur_x == -125 && scene.sprite(1).cur_y == 27);
    CHECK(scene.sprite(1).scale == 1.75f);
    CHECK(scene.restore_state(expression_save, &error));
    CHECK(scene.sprite(0).img.rgba == composited);
    CHECK(scene.sprite(0).image == "bst\\body" && scene.sprite(0).expression == "bst\\face");
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).img.rgba == clean);
    CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(0).visible);
    CHECK(scene.sprite(1).visible && scene.sprite(2).visible);
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).visible && !scene.sprite(1).visible);
    CHECK(scene.sprite(0).cur_x == -40 && scene.sprite(0).scale == 1);
    CHECK(scene.sprite(1).cur_x == -125 && scene.sprite(1).scale == 1.75f);
    CHECK(scene.advance_to_next_text());
    for (size_t i=0;i<4;++i) CHECK(!scene.sprite(i).visible);
    CHECK(scene.sprite(4).visible); // raw30 only dismisses native layers 1..4

    ClassicScript hidden;
    hidden.words(0x64,uint16_t(-240),0,0,0);hidden.words(0x64,160,0,1,0);
    hidden.words(0x5C,9,40,99,0);hidden.text(0x4C,"HIDDEN");
    for(uint8_t i=0;i<2;++i) {
        hidden.words(0x65,100,441,277,16+i);hidden.sprite(0x2B,i,"bst\\body");
    }
    hidden.text(0x4C,"VISIBLE");
    write_file(data / "MES/hidden.mes",hidden.bytes);
    CHECK(scene.load_script((data / "MES/hidden.mes").string()));CHECK(scene.advance_to_next_text());
    auto old_hidden=snapshot();
    // Build an early v4 fixture whose absent body layers have default coords.
    size_t cursor=24;
    auto read32=[&]() { uint32_t n=0;for(int i=0;i<4;++i)n|=uint32_t(old_hidden[cursor++])<<(8*i);return n; };
    auto skip_string=[&]() {const auto length=read32();cursor+=length;};
    skip_string();cursor+=16;const auto variables=read32();cursor+=variables*12;skip_string();
    const auto choices=read32();for(uint32_t i=0;i<choices;++i){skip_string();skip_string();}
    cursor+=3;skip_string();skip_string();cursor+=31;
    const auto layers=read32();for(uint32_t i=0;i<layers;++i){cursor+=4;skip_string();}
    CHECK(read32()==16);
    for(int i=0;i<16;++i) {
        skip_string();skip_string();cursor+=25;
        std::fill(old_hidden.begin()+cursor,old_hidden.begin()+cursor+8,0);cursor+=8;
    }
    old_hidden.erase(old_hidden.end()-69,old_hidden.end()-5);old_hidden[8]=4;
    const auto size=uint32_t(old_hidden.size()-24);
    for(int i=0;i<4;++i)old_hidden[12+i]=uint8_t(size>>(8*i));
    uint64_t hash=14695981039346656037ull;
    for(size_t i=24;i<old_hidden.size();++i){hash^=old_hidden[i];hash*=1099511628211ull;}
    for(int i=0;i<8;++i)old_hidden[16+i]=uint8_t(hash>>(8*i));
    CHECK(scene.restore_state(old_hidden,&error));
    CHECK(scene.current_line()=="HIDDEN" && !scene.sprite(0).visible && !scene.sprite(1).visible);
    CHECK(scene.sprite(0).cur_x==-240 && scene.sprite(1).cur_x==160);
    scene.set_variable(9,40,12);
    auto repaired=snapshot();CHECK(scene.restore_state(repaired,&error));
    CHECK(scene.variable(9,40)==12); // recovery must not execute earlier assignments
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).visible && scene.sprite(1).visible);
    CHECK(scene.sprite(0).cur_x==-240 && scene.sprite(1).cur_x==160);

    // Character names below are fixture dialogue, not game identifiers or
    // a whitelist: the importer reads arbitrary speakers from the scenario.
    ClassicScript pc;
    pc.string(0x30, "bg\\room");
    pc.words(0x64, uint16_t(-77), 15, 0, 0);
    pc.words(0x5C, 9, 40, 99, 0); // must not run when importing a save
    pc.sprite(0x2B, 0, "bst\\body");
    pc.bytes.insert(pc.bytes.end(), {3,77,0});
    pc.text(0x4B, "Maya"); pc.text(0x4C, "SAVEDINANOTHERTRANSLATION");
    pc.bytes.insert(pc.bytes.end(), {7,0,0,3,78,0}); pc.text(0x4B,"Sakura"); pc.text(0x4C, "NEXT");
    pc.bytes.insert(pc.bytes.end(), {7,0,0,3,79,0}); pc.text(0x4B,"Yume"); pc.text(0x4C, "QUESTION");
    pc.bytes.insert(pc.bytes.end(), {7,0,0,4,80,0,8,1,0});
    pc.string(0x44, "01"); pc.text(0x4D, "FIRSTOPTION");
    pc.string(0x44, "02"); pc.text(0x4D, "SECONDOPTION");
    pc.bytes.insert(pc.bytes.end(), {9,0,0});
    pc.string(0x35, "01"); pc.text(0x4C, "FIRSTBRANCH");
    pc.string(0x35, "02"); pc.text(0x4C, "SECONDBRANCH");
    pc.bytes.push_back(0);
    write_file(data / "MES/pc.mes", pc.bytes);
    std::vector<uint8_t> native(0x2B20, 0);
    const auto u32 = [&](size_t at, uint32_t value) {
        for (int i = 0; i < 4; ++i) native[at+i] = uint8_t(value>>(8*i));
    };
    const auto str = [&](size_t at, const std::string& value) {
        std::copy(value.begin(), value.end(), native.begin()+at);
    };
    u32(0,1); str(4,"pc"); str(0x84,"bg\\room"); str(0x104,"bst\\body");
    str(0x184,"bst\\body"); native[0x184]=0; // hidden stale record
    u32(0x804,uint32_t(-1)); u32(0x810,0xFFFFFF); // other language's PC cannot be used
    u32(0x814,77); u32(0x818,78); u32(0x81C,7);
    native[0xFF0+9*100+40]=12;
    scene.set_variable(100,7,1);
    CHECK(scene.restore_pc_save(native,&error)); CHECK(error.empty());
    CHECK(scene.current_line()=="SAVEDINANOTHERTRANSLATION" && scene.speaker()=="Maya");
    CHECK(scene.variable(9,40)==12 && scene.variable(100,7)==1);
    CHECK(scene.sprite(0).visible && scene.sprite(0).cur_x==-77 && scene.sprite(0).cur_y==15);
    CHECK(!scene.sprite(1).visible); CHECK(scene.advance_to_next_text()); CHECK(scene.current_line()=="NEXT" && scene.speaker()=="Sakura");
    const auto before_import_error=snapshot();
    auto damaged_pc=native; damaged_pc[0]=2;
    CHECK(!scene.restore_pc_save(damaged_pc,&error)); CHECK(snapshot()==before_import_error);
    damaged_pc=native; damaged_pc.resize(0x2B1F);
    CHECK(!scene.restore_pc_save(damaged_pc,&error)); CHECK(snapshot()==before_import_error);
    damaged_pc=native; damaged_pc[0x814]=200;
    CHECK(!scene.restore_pc_save(damaged_pc,&error)); CHECK(snapshot()==before_import_error);
    damaged_pc=native; std::fill(damaged_pc.begin()+4,damaged_pc.begin()+132,'a');
    CHECK(!scene.restore_pc_save(damaged_pc,&error)); CHECK(snapshot()==before_import_error);
    // Native transforms and facial expressions override script placement.
    str(0x384,"bst\\face");
    u32(0x14D0,uint32_t(-91));u32(0x14D4,28);u32(0x14D8,175);
    u32(0x14E8,10);u32(0x14EC,20);
    CHECK(scene.restore_pc_save(native,&error));
    CHECK(scene.sprite(0).expression=="bst\\face");
    CHECK(scene.sprite(0).cur_x==-91 && scene.sprite(0).cur_y==28);
    CHECK(scene.sprite(0).scale==1.75f && scene.sprite(0).x==10 && scene.sprite(0).y==20);
    u32(0x814,80); u32(0x818,80); u32(0x81C,9);
    CHECK(scene.restore_pc_save(native,&error)); CHECK(error.empty());
    CHECK(scene.waiting_for_choice() && scene.choices().size()==2);
    CHECK(scene.current_line()=="QUESTION" && scene.choices()[1].text=="SECONDOPTION");
    const auto exported=data/"saves/DC2PC01.dat";
    CHECK(scene.save_state(exported.string()));
    std::ifstream exported_file(exported,std::ios::binary);
    std::vector<uint8_t> exported_bytes((std::istreambuf_iterator<char>(exported_file)),{});exported_file.close();
    CHECK(exported_bytes.size()==0x2B20 && exported_bytes[0]==1);
    CHECK(exported_bytes[0x818]>0 && exported_bytes[0x81C]==9);
    CHECK(exported_bytes[0x1389]>=1 && exported_bytes[0x1389]<=12);
    CHECK(exported_bytes[0x138A]>=1 && exported_bytes[0x138A]<=31);
    CHECK(scene.restore_pc_save(exported_bytes,&error));CHECK(scene.waiting_for_choice());
    u32(0x814,79); u32(0x818,80); u32(0x81C,7);
    CHECK(scene.restore_pc_save(native,&error)); CHECK(scene.current_line()=="QUESTION" && scene.speaker()=="Yume");
    u32(0x814,80); u32(0x81C,9); CHECK(scene.restore_pc_save(native,&error));
    CHECK(scene.choose(1)); CHECK(scene.advance_to_next_text()); CHECK(scene.current_line()=="SECONDBRANCH");
}
void native_sprite_placement_regressions(const fs::path& root) {
    const auto data=root/"native-sprites";
    const auto image=data/"GRP/BST/cropped.CRX";
    write_image(image,64,36);
    std::ifstream input(image,std::ios::binary);
    std::vector<uint8_t> cropped((std::istreambuf_iterator<char>(input)),{});input.close();
    cropped[4]=44;cropped[5]=1; // CRX crop starts at (300,114) in the canvas.
    cropped[6]=114;write_file(image,cropped);
    for(const auto version : {uint16_t(0xAAB6),uint16_t(0xABB6)}) {
        for(const float zoom : {1.f,1.4f}) for(const int percent : {65,78}) {
            Script script;
            script.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,uint8_t(version>>8),0};
            script.slot(4,"BST\\cropped");
            script.bytes.insert(script.bytes.end(),{3,0,0});script.text("SAVED");
            script.words(0x8B,248,uint16_t(-40),0,0);
            script.bytes.insert(script.bytes.end(),{3,1,0});script.text("MOVED");script.bytes.push_back(0);
            write_file(data/"MES/sprite.mes",script.bytes);
            dc4scene::SceneRunner scene(data.string());std::string error;
            CHECK(scene.load_script((data/"MES/sprite.mes").string()));CHECK(scene.advance_to_next_text());
            std::vector<uint8_t> native;CHECK(scene.capture_pc_save(&native,&error));
            auto number=[&](size_t at,float value){std::memcpy(native.data()+at,&value,4);};
            auto integer=[&](size_t at,uint32_t value){for(int i=0;i<4;++i)native[at+i]=uint8_t(value>>(i*8));};
            const size_t record=0x18E20+10*960;
            // Independent native PC fields, matching the reported sprite scales
            // with a nonzero origin and pivot; no emulator companion is used.
            number(record,228);number(record+4,-40);
            number(record+120,float(percent));number(record+124,float(percent));
            number(record+144,512);number(record+148,318);
            for(const size_t at : {size_t(0x18E20),record}) {
                number(at+28,zoom);number(at+32,zoom);integer(at+44,1);
            }
            number(0x18E20+36,412);number(0x18E20+40,588);
            number(record+36,432);number(record+40,528);
            CHECK(scene.restore_pc_save(native,&error));
            const float expected_scale=percent/100.f;
            CHECK(std::abs(scene.sprite(0).scale-expected_scale)<0.000001f);
            CHECK(scene.sprite(0).cur_x==228 && scene.sprite(0).cur_y==-40);
            CHECK(scene.sprite(0).x==512 && scene.sprite(0).y==318);
            scene.draw(-1);const auto frame=scene.frame();
            // Check a pixel near the expected top-left of the cropped sprite.
            const int crop_left=percent==65?603:576;
            const int crop_top=percent==65?146:120;
            const int x=int(std::lround(432+(crop_left-432)*zoom));
            const int y=int(std::lround(528+(crop_top-528)*zoom));
            if(x>=0 && x<dc4scene::kScreenW && y>=0 && y<dc4scene::kScreenH)
                CHECK(frame[(size_t(y)*dc4scene::kScreenW+x)*4]==240);
            CHECK(scene.capture_pc_save(&native,&error));
            CHECK(scene.restore_pc_save(native,&error));scene.draw(-1);CHECK(scene.frame()==frame);
            CHECK(scene.camera_scale()==zoom);
            CHECK(scene.advance_to_next_text());CHECK(scene.current_line()=="MOVED");
            CHECK(scene.sprite(0).cur_x==248 && scene.sprite(0).cur_y==-40);
            // Camera multiplication and native export can round the float scale.
            CHECK(std::abs(scene.sprite(0).scale-expected_scale)<0.000001f && scene.sprite(0).x==512);
        }
    }
}
void native_save_regressions(const fs::path& root) {
    const auto data=root/"native";
    Script script;
    script.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,0xAA,0};
    write_image(data/"GRP/BG/native.CRX",160,100);
    script.slot(1,"BG\\native");
    script.bytes.insert(script.bytes.end(),{3,0,0});script.text("FIRST");
    script.bytes.insert(script.bytes.end(),{3,1,0});script.text("SECOND");script.bytes.push_back(0);
    write_file(data/"MES/native.mes",script.bytes);
    dc4scene::SceneRunner scene(data.string());std::string error;
    CHECK(scene.load_script((data/"MES/native.mes").string()));CHECK(scene.advance_to_next_text());
    scene.set_variable(9,40,12);scene.set_variable(100,101,0);
    const auto save=data/"saves/DC403.dat";
    CHECK(scene.save_state(save.string()));
    std::ifstream file(save,std::ios::binary);std::vector<uint8_t> native((std::istreambuf_iterator<char>(file)),{});file.close();
    CHECK(native.size()==0x56FE4);CHECK(native[8]=='n');CHECK(native[0x184EC+940]==12);
    auto scalar=[&](size_t offset){float value;std::memcpy(&value,native.data()+offset,4);return value;};
    const size_t renderer=0x18E20;
    const float scale=scalar(renderer+120)/100.f;
    // Apply the PC renderer's pivot formula: the image covers the screen
    // with its excess height centred, rather than shifting to the right.
    CHECK(std::abs(scale-8.f)<0.001f);
    CHECK(std::abs(scalar(renderer)+scalar(renderer+144)*(1-scale))<0.01f);
    CHECK(std::abs(scalar(renderer+4)+scalar(renderer+148)*(1-scale)+40)<0.01f);
    CHECK(native[0x1873A]>=1 && native[0x1873A]<=12);
    CHECK(native[0x1873B]>=1 && native[0x1873B]<=31);
    CHECK(fs::is_regular_file(save.string()+".arisa"));
    CHECK(scene.advance_to_next_text());CHECK(scene.current_line()=="SECOND");
    CHECK(scene.load_state(save.string()));CHECK(scene.current_line()=="FIRST");
    // The native record loads independently, with no emulator companion.
    CHECK(scene.advance_to_next_text());CHECK(scene.restore_pc_save(native,&error));CHECK(scene.current_line()=="FIRST");
    CHECK(scene.variable(100,101)==0);CHECK(scene.variable(9,40)==12);
    CHECK(scene.advance_to_next_text());CHECK(scene.current_line()=="SECOND");
    auto snapshot=[&](){std::vector<uint8_t> bytes;CHECK(scene.capture_state(&bytes,&error));return bytes;};
    const auto before=snapshot();auto invalid=native;invalid.resize(0x1000);
    CHECK(!scene.restore_pc_save(invalid,&error));CHECK(snapshot()==before);
    invalid=native;invalid[0xAFC]=77;CHECK(!scene.restore_pc_save(invalid,&error));CHECK(snapshot()==before);
    invalid=native;
    const std::string missing="SE\\missing";
    std::copy(missing.begin(),missing.end(),invalid.begin()+0xA60);invalid[0xAE0]=1;
    CHECK(!scene.restore_pc_save(invalid,&error));CHECK(snapshot()==before);
    // Simulate a PC overwrite. A stale companion must never win over native.
    native[0xAFC]=1;write_file(save,native);CHECK(scene.load_state(save.string()));CHECK(scene.current_line()=="SECOND");
    // Translation byte lengths differ, but the native checkpoint stays stable.
    script.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,0xAA,0};
    script.bytes.insert(script.bytes.end(),{3,0,0});script.text("MUCHLONGERTRANSLATEDFIRSTLINE");
    script.bytes.insert(script.bytes.end(),{3,1,0});script.text("TRANSLATEDSECOND");script.bytes.push_back(0);
    write_file(data/"MES/native.mes",script.bytes);
    CHECK(scene.restore_pc_save(native,&error));CHECK(scene.current_line()=="TRANSLATEDSECOND");
    Script choice;
    choice.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,0xAA,0};
    choice.bytes.insert(choice.bytes.end(),{3,0,0});choice.text("QUESTION");
    choice.bytes.insert(choice.bytes.end(),{4,1,0,9,1,0});
    choice.string(0x5C,"left");choice.string(0x6C,"LEFT");
    choice.string(0x5C,"right");choice.string(0x6C,"RIGHT");
    choice.bytes.insert(choice.bytes.end(),{10,0,0});
    choice.string(0x4B,"left");choice.text("LEFTBRANCH");choice.bytes.push_back(0);
    choice.string(0x4B,"right");choice.text("RIGHTBRANCH");choice.bytes.push_back(0);
    write_file(data/"MES/choice.mes",choice.bytes);
    CHECK(scene.load_script((data/"MES/choice.mes").string()));CHECK(scene.advance_to_next_text());
    CHECK(!scene.advance_to_next_text());CHECK(scene.waiting_for_choice());
    CHECK(scene.capture_pc_save(&native,&error));
    CHECK(scene.choose(0));CHECK(scene.advance_to_next_text());CHECK(scene.current_line()=="LEFTBRANCH");
    CHECK(scene.restore_pc_save(native,&error));
    CHECK(scene.waiting_for_choice() && scene.choices().size()==2 && scene.current_line()=="QUESTION");
    CHECK(scene.choose(1));CHECK(scene.advance_to_next_text());CHECK(scene.current_line()=="RIGHTBRANCH");
    // PC changes its scale divisor at raw 1000. Large zooms must use
    // ten-thousandths so 10x does not silently reload as 0.1x.
    for(const auto dimensions : {std::pair<int,int>{128,72},{64,36}}) {
        write_image(data/"GRP/BG/native.CRX",dimensions.first,dimensions.second);
        Script zoom;zoom.bytes={2,0,0,0,3,0,0,0,3,0,0,0,99,0,100,0,0xB6,0xAA,0};
        zoom.slot(1,"BG\\native");zoom.bytes.insert(zoom.bytes.end(),{3,0,0});zoom.text("ZOOM");zoom.bytes.push_back(0);
        write_file(data/"MES/zoom.mes",zoom.bytes);
        CHECK(scene.load_script((data/"MES/zoom.mes").string()));CHECK(scene.advance_to_next_text());
        CHECK(scene.capture_pc_save(&native,&error));
        const float raw=scalar(renderer+120), decoded=raw/(raw>=1000?10000.f:100.f);
        CHECK(std::abs(decoded-1280.f/dimensions.first)<0.001f);
        CHECK(std::abs(scalar(renderer)+scalar(renderer+144)*(1-decoded))<0.01f);
        CHECK(std::abs(scalar(renderer+4)+scalar(renderer+148)*(1-decoded))<0.01f);
    }
}
// An animated map can clear the dialogue before the VM pauses for a choice.
// Saving while the transition is running must still leave an existing slot intact.
void choice_slot_regressions(const fs::path& root) {
    for (int version : {0xAAB6, 0xABB6, 0x9D72, 0x9872}) {
        const auto data = root / std::to_string(version);
        const bool dc4_game = version == 0xAAB6 || version == 0xABB6;
        const bool dm = version == 0x9D72;
        Script script;
        script.bytes[4] = dm ? 3 : 6;
        script.bytes[10] = uint8_t(version);
        script.bytes[11] = uint8_t(version >> 8);
        script.bytes.insert(script.bytes.end(), {4,0,0});
        if (dc4_game) script.bytes.insert(script.bytes.end(), {0x15,1,0});
        script.bytes.insert(script.bytes.end(), {uint8_t(dc4_game ? 9 : dm ? 7 : 8),1,0});
        for (const char* label : {"left", "right"}) {
            script.string(dc4_game ? 0x5C : dm ? 0x43 : 0x44, label);
            script.text(label, dc4_game ? 0x6C : dm ? 0x50 : 0x51);
        }
        script.bytes.insert(script.bytes.end(), {uint8_t(dc4_game ? 10 : 9),0,0});
        for (const char* label : {"left", "right"}) {
            script.string(dc4_game ? 0x4B : dm ? 0x34 : 0x35, label);
            script.text(label, dc4_game ? 0x6B : dm ? 0x4F : 0x50);
            script.bytes.push_back(0);
        }
        const auto path = data / "MES/main.mes";
        write_file(path, script.bytes);
        const auto slot = dc4::save_target(data / "saves", version, 1);
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(true);
        CHECK(scene.load_script(path.string()));
        scene.advance_to_next_text();
        if (dc4_game) {
            CHECK(scene.waiting_for_time());
            write_file(slot, {1,2,3});
            CHECK(!scene.save_state(slot.string()));
            CHECK(fs::file_size(slot) == 3 && !fs::exists(slot.string() + ".arisa"));
            scene.finish_script_wait();
            if (!scene.waiting_for_choice()) scene.advance_to_next_text();
        }
        CHECK(scene.waiting_for_choice() && scene.current_line().empty());
        CHECK(scene.save_state(slot.string()));
        CHECK(fs::exists(slot.string() + ".arisa"));
        for (int pick : {0,1}) {
            dc4scene::SceneRunner loaded(data.string());
            if (dc4_game) loaded.set_variable(100,112,1);
            CHECK(loaded.load_state(slot.string()));
            CHECK(loaded.current_line().empty() && loaded.waiting_for_choice());
            CHECK(loaded.choices().size() == 2 && loaded.choices()[pick].text == (pick ? "right" : "left"));
            CHECK(loaded.choose(pick));
            CHECK(loaded.advance_to_next_text());
            CHECK(loaded.current_line() == (pick ? "right" : "left"));
        }
    }
}
void dc2dm_scene_regressions(const fs::path& root) {
    struct DmScript : Script {
        DmScript() { bytes[10] = 0x72; bytes[11] = 0x9D; }
        void labels() {
            dc4::MesFile mes; CHECK(mes.load(bytes.data(),bytes.size()));
            dc4::MesStream stream(mes); dc4::MesCommand c;
            std::vector<uint32_t> offsets(1,3);
            while(stream.next(&c)) if(c.op==3 || c.op==4) {
                const size_t id=c.p1 | size_t(c.p2)<<8;
                if(id>=offsets.size()) offsets.resize(id+1,3);
                offsets[id]=c.pos;
            }
            std::vector<uint8_t> indexed(4+offsets.size()*6,0);
            indexed[0]=uint8_t(offsets.size());indexed[1]=uint8_t(offsets.size()>>8);
            for(size_t i=0;i<offsets.size();++i) {
                for(int n=0;n<4;++n)indexed[4+i*4+n]=uint8_t(offsets[i]>>(8*n));
                indexed[4+offsets.size()*4+i*2]=uint8_t(i);
                indexed[5+offsets.size()*4+i*2]=uint8_t(i>>8);
            }
            indexed.insert(indexed.end(),bytes.begin()+10,bytes.end());bytes.swap(indexed);
        }
        void param(uint8_t op, uint8_t value, const std::string& name) {
            bytes.push_back(op); bytes.push_back(value);
            bytes.insert(bytes.end(), name.begin(), name.end()); bytes.push_back(0);
        }
        void text(uint8_t op, const std::string& value) {
            bytes.push_back(op);
            for (unsigned char ch : value) bytes.push_back(uint8_t(ch - 0x20));
            bytes.push_back(0);
        }
        void end_group() { bytes.insert(bytes.end(), {0x17, 1, 0}); }
        void button(int x, int y, int w, int h, const char* action, int sheet = 21) {
            words(0x54, x, y, x + w, y + h); string(0x3D, action);
            words(0x55, x, y, 0, 0); words(0x57, w, h, sheet, 99);
            words(0x55, x, y, 32, 0); words(0x57, w, h, sheet, 1);
            if (std::strcmp(action, ":qs") == 0 || std::strcmp(action, ":ql") == 0 ||
                std::strcmp(action, ":torisetu") == 0) {
                words(0x55, x, y, 0, 32); words(0x57, w, h, sheet, 2);
                words(0x55, 616, 348, 32, 32); words(0x57, 28, 28, sheet, 2);
            }
        }
    };
    const auto data = root / "dc2dm";
    write_image(data / "GRP/SYSTEM/MESWIN.CRX", 64, 64);
    write_image(data / "GRP/SYSTEM/ADVMENU_CHIP.CRX", 64, 64);
    write_image(data / "GRP/BST/sprite.CRX", 64, 36);
    DmScript ui;
    ui.param(0x2C, 0, "SYSTEM\\MESWIN");
    ui.button(907, 416, 38, 37, ":n"); ui.end_group();
    ui.button(640, 420, 28, 28, ":torisetu");
    ui.button(676, 420, 28, 28, ":auto");
    ui.button(856, 420, 28, 28, ":option");
    const std::pair<int, const char*> persistence_controls[] = {
        {300, ":ds"}, {340, ":dl"}, {380, ":qsave"}, {420, ":qload"}, {748, ":qs"}, {784, ":ql"}};
    for (const auto& control : persistence_controls) ui.button(control.first, 420, 28, 28, control.second);
    ui.button(620, 424, 16, 22, ":n"); ui.end_group();
    ui.button(100, 100, 28, 28, "confirmation"); ui.end_group();
    for (int i = 0; i < 5; ++i) {
        const std::string tag = ":" + std::to_string(i + 1);
        ui.button(300, 64 + i * 60, 28, 28, tag.c_str());
        ui.words(0x55, 300, 64 + i * 60, 0, 32); ui.words(0x57, 28, 28, 21, 2);
        ui.words(0x56, 312, 80 + i * 60, 135, 99); ui.string(0x44, "");
    }
    ui.end_group();
    ui.bytes.push_back(0);
    write_file(data / "MES/start.mes", ui.bytes);
    DmScript sidebar;
    sidebar.words(0x5A, 860, 16, 0, 0); sidebar.words(0x57, 32, 32, 22, 1);
    sidebar.button(872, 72, 28, 28, "save", 22);
    sidebar.button(872, 144, 28, 28, "config", 22);
    sidebar.button(872, 252, 28, 28, "return", 22);
    sidebar.bytes.insert(sidebar.bytes.end(), {0x09, 0, 0});
    sidebar.button(10, 10, 28, 28, "title", 22);
    sidebar.bytes.push_back(0);
    write_file(data / "MES/advmenu.mes", sidebar.bytes);
    DmScript story;
    story.string(0x34, "autoload");
    story.bytes.insert(story.bytes.end(), {4, 1, 0});
    story.bytes.insert(story.bytes.end(), {0x19, 0, 0});
    story.string(0x3D, "autoload");
    story.words(0x6B, 20, 40, 0, 0);
    story.words(0x6B, 100, 512, 322, 16);
    story.param(0x2B, 2, "BST\\sprite");
    story.param(0x2E, 0, ".");
    story.bytes.insert(story.bytes.end(), {3, 7, 0});
    story.text(0x4D, "CAPTION"); story.text(0x4E, "Sakura");
    story.text(0x4F, "FIRST_LINE");
    story.bytes.insert(story.bytes.end(), {6, 0, 0, 3, 8, 0});
    story.text(0x50, "CAPTION"); story.text(0x4F, "SECOND");
    story.text(0x4F, "\x82\xa0_");
    const std::string mixed_line = "\x81\x75" "Bukan,_bukan,_hurufnya_beda._Karena_dia_\n"
        "menenun_(\x90\x44/Ori),_makanya_Orihime" "\x81\x76";
    story.text(0x4F, mixed_line);
    story.text(0x4F, "\x82\xa0\x82\xa2\x82\xa4_PC_\x82\xa6\x82\xa8");
    story.bytes.push_back(0);
    story.labels();
    write_file(data / "MES/story.mes", story.bytes);
    dc4scene::SceneRunner scene(data.string());
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    CHECK(scene.buttons().size() == 10);
    CHECK(scene.load_script((data / "MES/story.mes").string()));
    const auto automatic_path=data/"SaveData/DC2DM02.dat";
    scene.set_auto_save_path(automatic_path.string());
    CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == "FIRST_LINE" && scene.speaker() == "Sakura");
    CHECK(fs::is_regular_file(automatic_path));
    CHECK(fs::is_regular_file(automatic_path.string()+".arisa"));
    dc4scene::SceneRunner automatic(data.string());
    CHECK(automatic.load_script((data/"MES/story.mes").string()));
    CHECK(automatic.load_state(automatic_path.string()));
    CHECK(automatic.current_line().empty());
    CHECK(automatic.advance_to_next_text() && automatic.current_line()=="FIRST_LINE");
    fs::remove(automatic_path.string()+".arisa");
    CHECK(automatic.load_state(automatic_path.string()));
    CHECK(automatic.current_line().empty());
    CHECK(automatic.advance_to_next_text() && automatic.current_line()=="FIRST_LINE");
    dc4scene::SceneRunner replay_auto(data.string());
    CHECK(replay_auto.load_script((data/"MES/story.mes").string()));
    replay_auto.set_variable(9,7,1);
    const auto replay_auto_path=data/"SaveData/replay.dat";
    replay_auto.set_auto_save_path(replay_auto_path.string());
    CHECK(replay_auto.advance_to_next_text());
    CHECK(!fs::exists(replay_auto_path));
    DmScript choice;
    choice.bytes.insert(choice.bytes.end(),{3,1,0});
    choice.text(0x4E,"Sakura");choice.text(0x4F,"QUESTION");
    choice.bytes.insert(choice.bytes.end(),{6,0,0,4,2,0,7,0,0});
    choice.string(0x43,"chosen");choice.text(0x50,"Choose");
    choice.bytes.insert(choice.bytes.end(),{9,0,0});
    choice.string(0x34,"chosen");choice.text(0x4F,"CHOSEN");choice.bytes.push_back(0);
    choice.labels();write_file(data/"MES/choice.mes",choice.bytes);
    dc4scene::SceneRunner choice_scene(data.string());
    CHECK(choice_scene.load_script((data/"MES/choice.mes").string()));
    CHECK(choice_scene.advance_to_next_text());
    CHECK(!choice_scene.advance_to_next_text() && choice_scene.waiting_for_choice());
    std::vector<uint8_t> choice_save;std::string choice_error;
    CHECK(choice_scene.capture_pc_save(&choice_save,&choice_error));
    CHECK(choice_scene.restore_pc_save(choice_save,&choice_error));
    CHECK(choice_scene.waiting_for_choice() && choice_scene.current_line()=="QUESTION");
    CHECK(choice_scene.choices().size()==1 && choice_scene.choices()[0].text=="Choose");
    CHECK(choice_scene.choose(0));
    CHECK(choice_scene.advance_to_next_text() && choice_scene.current_line()=="CHOSEN");
    scene.set_variable(100,1,1);
    CHECK(scene.variable(10,1)==1);
    scene.set_variable(10,2,1);
    CHECK(scene.variable(100,2)==1 && scene.variable(100,100)==0);
    std::vector<uint8_t> native;
    std::string native_error;
    CHECK(scene.capture_pc_save(&native,&native_error));
    CHECK(native.size()==0x3FE0 && native[0]==0xE1 && native[1]==0x3F);
    dc4scene::SceneRunner imported(data.string());
    CHECK(imported.load_script((data / "MES/story.mes").string()));
    CHECK(imported.restore_pc_save(native,&native_error));
    CHECK(imported.current_line()=="FIRST_LINE" && imported.speaker()=="Sakura");
    CHECK(imported.sprite(0).cur_x==20 && imported.sprite(0).cur_y==40);
    CHECK(imported.sprite(0).x==512 && imported.sprite(0).y==322);
    CHECK(imported.variable(100,1)==1 && imported.variable(100,2)==1);
    CHECK(imported.advance_to_next_text() && imported.current_line()=="SECOND");
    auto broken=native;broken[0]=0;
    CHECK(!imported.restore_pc_save(broken,&native_error));
    CHECK(imported.current_line()=="SECOND");
    const auto native_path=data/"SaveData/DC2DM04.dat";
    CHECK(scene.save_state(native_path.string()));
    CHECK(fs::is_regular_file(native_path.string()+".arisa"));
    CHECK(imported.load_state(native_path.string()));
    CHECK(imported.current_line()=="FIRST_LINE");
    native[4]^=1;write_file(native_path,native);
    CHECK(imported.load_state(native_path.string()));
    CHECK(imported.current_line()=="FIRST_LINE");
    CHECK(scene.visible_text() == u"FIRST LINE");
    CHECK(scene.sprite(0).visible && scene.sprite(0).img.valid());
    CHECK(scene.sprite(0).cur_x == 20 && scene.sprite(0).cur_y == 40);
    CHECK(scene.sprite(0).x == 512 && scene.sprite(0).y == 322);
    const auto* action = scene.hit_test(850, 530);
    CHECK(action && *action == ":auto");
    action = scene.hit_test(1075, 530); CHECK(action && *action == ":option");
    CHECK(scene.set_sidebar_visible(true));
    action = scene.hit_test(1095, 95); CHECK(action && *action == ":ds");
    action = scene.hit_test(1095, 185); CHECK(action && *action == ":aaconfig");
    action = scene.hit_test(1095, 320); CHECK(action && *action == ":sidebarclose");
    CHECK(scene.hit_test(15, 15) == nullptr);
    CHECK(scene.hit_test(850, 530) == nullptr);
    scene.set_pointer(-1, -1, false); scene.draw(-1); const auto sidebar_normal = scene.frame();
    scene.set_pointer(1095, 95, false); scene.draw(-1); CHECK(scene.frame() != sidebar_normal);
    CHECK(scene.set_sidebar_visible(false));
    scene.set_taskbar_visible(false);
    action = scene.hit_test(1140, 525); CHECK(action && *action == ":n");
    CHECK(scene.hit_test(1270, 710) == nullptr);
    scene.set_taskbar_visible(true); scene.set_message_visible(false);
    scene.draw(-1);
    CHECK(scene.frame()[(size_t(50) * 1280 + 25) * 4] > 200);
    CHECK(scene.frame()[(size_t(50) * 1280 + 24) * 4] == 0);
    std::vector<uint8_t> snapshot;
    CHECK(scene.capture_state(&snapshot));
    dc4scene::SceneRunner restored(data.string());
    CHECK(restored.restore_state(snapshot)); restored.set_message_visible(true);
    CHECK(restored.buttons().size() == 10);
    action = restored.hit_test(850, 530); CHECK(action && *action == ":auto");
    restored.set_message_visible(false); restored.draw(-1);
    CHECK(restored.frame() == scene.frame());
    CHECK(scene.advance_to_next_text()); CHECK(scene.current_line() == "SECOND");
    CHECK(scene.advance_to_next_text());
    CHECK(scene.visible_text().size() == 2 && scene.visible_text().back() == u'_');
    CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == mixed_line);
    CHECK(scene.visible_text() == u"\u300cBukan, bukan, hurufnya beda. Karena dia \n"
        u"menenun (\u7e54/Ori), makanya Orihime\u300d");
    CHECK(scene.advance_to_next_text());
    CHECK(scene.visible_text() == u"\u3042\u3044\u3046_PC_\u3048\u304a");

    scene.set_message_visible(true);
    const auto normal_save = data / "saves/normal.dc4sav";
    const auto replay_save = data / "saves/replay.dc4sav";
    CHECK(scene.save_load_allowed());
    CHECK(scene.save_state(normal_save.string()));
    for (const auto& control : persistence_controls) {
        action = scene.hit_test(int(control.first * 1.25) + 5, 530);
        CHECK(action && *action == control.second);
    }
    scene.set_pointer(-1, -1, false); scene.draw(-1);
    const auto normal_toolbar_frame = scene.frame();
    CHECK(scene.set_sidebar_visible(true));
    scene.set_variable(9, 7, 1);
    CHECK(!scene.save_load_allowed() && !scene.sidebar_visible());
    CHECK(!scene.set_sidebar_visible(true) && !scene.sidebar_visible());
    CHECK(!scene.save_state(replay_save.string()));
    CHECK(!fs::exists(replay_save));
    const auto replay_line = scene.current_line();
    CHECK(!scene.load_state(normal_save.string()));
    CHECK(scene.current_line() == replay_line && scene.variable(9, 7) == 1);
    scene.set_pointer(-1, -1, false); scene.draw(-1);
    const auto disabled_frame = scene.frame();
    for (const int x : {940, 985}) {
        const size_t pixel = (size_t(530) * 1280 + x) * 4;
        CHECK(normal_toolbar_frame[pixel + 2] == 40 && disabled_frame[pixel + 2] == 240);
    }
    bool only_quick_icons_changed = true;
    for (int y = 0; y < 720; ++y) for (int x = 0; x < 1280; ++x) {
        const bool quick_icon = y >= 525 && y < 560 && ((x >= 935 && x < 970) || (x >= 980 && x < 1015));
        const size_t pixel = (size_t(y) * 1280 + x) * 4;
        if (!quick_icon && std::memcmp(normal_toolbar_frame.data() + pixel, disabled_frame.data() + pixel, 4) != 0)
            only_quick_icons_changed = false;
    }
    CHECK(only_quick_icons_changed);
    for (const auto& control : persistence_controls) {
        const int x = int(control.first * 1.25) + 5;
        action = scene.hit_test(x, 530); CHECK(action && *action == ":disabled");
        scene.set_pointer(x, 530, false); scene.draw(-1); CHECK(scene.frame() == disabled_frame);
        scene.set_pointer(x, 530, true); scene.draw(-1); CHECK(scene.frame() == disabled_frame);
    }
    action = scene.hit_test(1075, 530); CHECK(action && *action == ":option");
    scene.set_pointer(1075, 530, false); scene.draw(-1); CHECK(scene.frame() != disabled_frame);
    action = scene.hit_test(850, 530); CHECK(action && *action == ":auto");
    std::vector<uint8_t> replay_snapshot;
    CHECK(scene.capture_state(&replay_snapshot));
    dc4scene::SceneRunner restored_replay(data.string());
    CHECK(restored_replay.restore_state(replay_snapshot));
    CHECK(!restored_replay.save_load_allowed());
    CHECK(!restored_replay.set_sidebar_visible(true) && !restored_replay.sidebar_visible());
    CHECK(!restored_replay.save_state(replay_save.string()));
    CHECK(!restored_replay.load_state(normal_save.string()));
    for (const auto& control : persistence_controls) {
        action = restored_replay.hit_test(int(control.first * 1.25) + 5, 530);
        CHECK(action && *action == ":disabled");
    }
    action = restored_replay.hit_test(1075, 530); CHECK(action && *action == ":option");
    restored_replay.finish_replay();
    CHECK(restored_replay.save_load_allowed() && restored_replay.variable(9, 7) == 0);
    CHECK(restored_replay.set_sidebar_visible(true));
    scene.finish_replay();
    CHECK(scene.save_load_allowed());
    CHECK(scene.load_state(normal_save.string()));
    action = scene.hit_test(1075, 530); CHECK(action && *action == ":option");
    for (const auto& control : persistence_controls) {
        action = scene.hit_test(int(control.first * 1.25) + 5, 530);
        CHECK(action && *action == control.second);
    }

    DmScript selection;
    selection.bytes.insert(selection.bytes.end(), {0x21, 0, 0});
    selection.button(370, 264, 28, 28, "chapter"); selection.end_group();
    selection.bytes.insert(selection.bytes.end(), {0x09, 0, 0});
    selection.string(0x34, "chapter"); selection.text(0x4F, "CHAPTER"); selection.bytes.push_back(0);
    write_file(data / "MES/selection.mes", selection.bytes);
    CHECK(scene.load_script((data / "MES/selection.mes").string()));
    scene.set_message_visible(true);
    CHECK(!scene.advance_to_next_text()); CHECK(scene.waiting_for_time());
    CHECK(scene.buttons().size() == 11);
    action = scene.hit_test(465, 332); CHECK(action && *action == "chapter");
    CHECK(scene.hit_test(850, 530) == nullptr);
    scene.draw(-1); const auto normal = scene.frame();
    scene.set_pointer(465, 332, false); scene.draw(-1);
    CHECK(scene.frame() != normal);
    CHECK(scene.jump_to_label("chapter")); CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == "CHAPTER");

    const std::vector<uint8_t> voice_sample{'X','P','C','M',8,0,0,0,0,0,0,0,
        1,0,1,0,0x44,0xAC,0,0,0x44,0xAC,0,0,1,0,8,0,129,130,131,132,133,134,135,136};
    write_file(data / "current.pcm", voice_sample);
    write_file(data / "next.pcm", voice_sample);
    DmScript voice_lines;
    voice_lines.string(0x36, "current"); voice_lines.text(0x4E, "Anzu"); voice_lines.text(0x4F, "VOICED");
    voice_lines.bytes.insert(voice_lines.bytes.end(), {6, 0, 0});
    voice_lines.text(0x4E, "Yoshiyuki"); voice_lines.text(0x4F, "UNVOICED");
    voice_lines.bytes.insert(voice_lines.bytes.end(), {6, 0, 0});
    voice_lines.string(0x37, "next"); voice_lines.text(0x4F, "NARRATION");
    voice_lines.bytes.insert(voice_lines.bytes.end(), {6, 0, 0});
    voice_lines.string(0x36, "next"); voice_lines.text(0x4E, "Yoshiyuki_/_Otome");
    voice_lines.text(0x4F, "JOINT"); voice_lines.bytes.push_back(0);
    write_file(data / "MES/voice-lines.mes", voice_lines.bytes);
    CHECK(scene.load_script((data / "MES/voice-lines.mes").string()));
    CHECK(scene.advance_to_next_text() && scene.last_voice() == "current");
    action = scene.hit_test(805, 530); CHECK(action && *action == ":torisetu");
    scene.set_pointer(-1, -1, false); scene.draw(-1); const auto voiced = scene.frame();
    CHECK(scene.advance_to_next_text() && scene.last_voice().empty());
    action = scene.hit_test(805, 530); CHECK(action && *action == ":disabled");
    std::vector<uint8_t> unvoiced;
    CHECK(scene.capture_state(&unvoiced));
    scene.set_pointer(-1, -1, false); scene.draw(-1); const auto silent = scene.frame();
    const size_t replay_pixel = (size_t(530) * 1280 + 805) * 4;
    CHECK(voiced[replay_pixel + 2] == 40 && silent[replay_pixel + 2] == 240);
    scene.set_pointer(805, 530, false); scene.draw(-1); CHECK(scene.frame() == silent);
    scene.set_pointer(805, 530, true); scene.draw(-1); CHECK(scene.frame() == silent);
    CHECK(scene.advance_to_next_text() && scene.last_voice().empty());
    action = scene.hit_test(805, 530); CHECK(action && *action == ":disabled");
    CHECK(scene.advance_to_next_text() && scene.last_voice() == "next");
    action = scene.hit_test(805, 530); CHECK(action && *action == ":torisetu");
    CHECK(scene.restore_state(unvoiced) && scene.last_voice().empty());
    action = scene.hit_test(805, 530); CHECK(action && *action == ":disabled");

    for (int count = 1; count <= 5; ++count) {
        DmScript choices;
        choices.text(0x4F, "QUESTION");
        choices.bytes.insert(choices.bytes.end(), {0x07, 1, 0});
        for (int i = 0; i < count; ++i) {
            choices.string(0x43, "branch" + std::to_string(i));
            choices.text(0x50, "OPTION_" + std::to_string(i));
        }
        choices.bytes.insert(choices.bytes.end(), {0x09, 0, 0});
        for (int i = 0; i < count; ++i) {
            choices.string(0x34, "branch" + std::to_string(i));
            choices.text(0x4F, "BRANCH" + std::to_string(i));
        }
        choices.bytes.push_back(0);
        write_file(data / "MES/choices.mes", choices.bytes);
        CHECK(scene.load_script((data / "MES/choices.mes").string()));
        CHECK(scene.advance_to_next_text()); CHECK(!scene.advance_to_next_text());
        CHECK(scene.waiting_for_choice() && scene.choices().size() == size_t(count));
        std::vector<uint8_t> saved;
        CHECK(scene.capture_state(&saved));
        const int top = int(std::lround((240 - count * 30) * 1.25));
        CHECK(scene.choice_at(350, top + 5) == -1);
        CHECK(scene.choice_at(380, top - 1) == -1);
        CHECK(!scene.choose(-1) && !scene.choose(count));
        for (int i = 0; i < count; ++i) {
            CHECK(scene.restore_state(saved));
            CHECK(scene.choice_at(380, top + 5 + i * 75) == i);
            scene.set_pointer(-1, -1, false); scene.draw(-1); const auto normal = scene.frame();
            scene.set_pointer(380, top + 5 + i * 75, false); scene.draw(-1);
            CHECK(scene.frame() != normal);
            const auto hovered = scene.frame();
            scene.set_pointer(380, top + 5 + i * 75, true); scene.draw(-1);
            CHECK(scene.frame() != hovered);
            CHECK(scene.choose(i)); CHECK(scene.advance_to_next_text());
            CHECK(scene.current_line() == "BRANCH" + std::to_string(i));
        }
    }
}

void dc2dm_game_regressions(const fs::path& data, const fs::path& root) {
    dc4scene::FontRenderer font;
    CHECK(font.load("C:/Windows/Fonts/msgothic.ttc", 0, 15, false));
    auto next_line = [](dc4scene::SceneRunner& scene) {
        for (int i = 0; i < 256; ++i) {
            if (scene.advance_to_next_text()) return true;
            if (!scene.last_error().empty() || scene.scene_ended() || scene.waiting_for_choice()) return false;
            if (!scene.pending_movie().empty()) scene.finish_movie();
            scene.finish_script_wait();
            scene.update(60000);
        }
        return false;
    };
    if(const char* saves=std::getenv("DC2DM_SAVE_DATA")) for(const auto& entry:fs::directory_iterator(saves)) {
        if(!entry.is_regular_file() || entry.path().filename().string().find("DC2DM")!=0 || entry.path().extension()!=".dat")continue;
        dc4scene::SceneRunner imported(data.string());
        imported.set_font(&font);
        if(!imported.load_state(entry.path().string())) {
            std::cerr<<entry.path()<<": "<<imported.last_error()<<'\n';CHECK(false);continue;
        }
        const bool automatic=imported.current_line().empty();
        const auto exported=root/entry.path().filename();
        if(!imported.save_state(exported.string())) {
            std::cerr<<entry.path()<<": "<<imported.last_error()<<'\n';CHECK(false);continue;
        }
        fs::remove(exported.string()+".arisa");
        dc4scene::SceneRunner restored(data.string());restored.set_font(&font);
        CHECK(restored.load_state(exported.string()));
        CHECK(restored.current_line()==imported.current_line());
        CHECK(restored.speaker()==imported.speaker());
        if(automatic) {CHECK(next_line(imported));CHECK(next_line(restored));}
        imported.draw(-1);restored.draw(-1);CHECK(restored.frame()==imported.frame());
        CHECK(next_line(imported));CHECK(next_line(restored));
        CHECK(restored.current_line()==imported.current_line());
        std::cout<<"DC2DM native round trip: "<<entry.path().filename()<<'\n';
    }
    {
        dc4scene::SceneRunner scene(data.string());
        scene.set_font(&font);
        CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
        CHECK(scene.load_script((data / "MES/mar_0129_e1.mes").string()));
        bool found = false;
        for (int line = 0; line < 300 && next_line(scene); ++line) {
            if (scene.current_line().find("Apa_yang_sebaiknya_aku_katakan_pada_Anzu") != std::string::npos) {
                found = true;
                break;
            }
        }
        CHECK(found && scene.last_voice().empty() && !scene.replay_voice());
        CHECK(!next_line(scene) && scene.waiting_for_choice());
        CHECK(scene.choices().size() == 2);
        CHECK(scene.choice_at(400, 230) == 0 && scene.choice_at(400, 305) == 1);
        std::vector<uint8_t> saved;
        CHECK(scene.capture_state(&saved));
        std::vector<uint8_t> native_choice;
        CHECK(scene.capture_pc_save(&native_choice));
        if (const char* captures = std::getenv("DC2DM_CHOICE_CAPTURES"))
            write_file(fs::path(captures) / "choice.dat", native_choice);
        dc4scene::SceneRunner native_restored(data.string());
        CHECK(native_restored.load_script((data / "MES/mar_0129_e1.mes").string()));
        CHECK(native_restored.restore_pc_save(native_choice));
        CHECK(native_restored.waiting_for_choice() && native_restored.choices().size() == 2);
        CHECK(native_restored.current_line() == scene.current_line() && native_restored.last_voice().empty());
        for (int branch = 0; branch < 2; ++branch) {
            CHECK(scene.restore_state(saved));
            scene.set_pointer(400, branch == 0 ? 230 : 305, false);
            scene.draw(-1);
            if (const char* captures = std::getenv("DC2DM_CHOICE_CAPTURES")) {
                fs::create_directories(captures);
                write_file(fs::path(captures) / ("choice-" + std::to_string(branch) + ".rgba"), scene.frame());
            }
            CHECK(scene.choose(branch) && next_line(scene));
            CHECK(scene.speaker() == "Yoshiyuki" && scene.last_voice().empty());
            auto first_line = scene.current_line();
            first_line.erase(std::remove(first_line.begin(), first_line.end(), '\n'), first_line.end());
            CHECK(first_line.find(branch == 0 ? "selamat_ulang_tahun_ya" : "tambah_tua_setahun_lagi") != std::string::npos);
            const std::string expected_voice = branch == 0 ? "ANZ022" : "ANZ028";
            bool first_voice = false, joined = false;
            for (int line = 0; line < 50 && next_line(scene); ++line) {
                if (!first_voice && !scene.last_voice().empty()) {
                    CHECK(scene.last_voice().find(expected_voice) != std::string::npos);
                    first_voice = true;
                }
                if (scene.current_line().find("Semuanya,_sekali_lagi_terima_kasih_buat_") != std::string::npos) {
                    CHECK(scene.last_voice().find("ANZ031") != std::string::npos);
                    joined = true;
                    break;
                }
            }
            CHECK(first_voice && joined);
        }
    }
    for (const auto& route : {std::pair<const char*, const char*>{"sce01", "MAR_0101_F1"},
                              {"sce02", "SIN_0326_F1"}, {"sce03", "SUC60_0811_A1_OTM"}}) {
        const int failures_before = failures;
        dc4scene::SceneRunner scene(data.string());
        scene.set_font(&font);
        CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
        CHECK(scene.load_script((data / "MES/sceselect.mes").string()));
        scene.set_variable(100, 1, 1); scene.set_variable(100, 2, 1);
        CHECK(!scene.advance_to_next_text());
        CHECK(scene.waiting_for_time() && scene.last_error().empty());
        const auto button = std::find_if(scene.buttons().begin(), scene.buttons().end(),
            [&](const auto& value) { return value.action == route.first; });
        CHECK(button != scene.buttons().end());
        if (button == scene.buttons().end()) continue;
        const auto* action = scene.hit_test(button->x + button->w / 2, button->y + button->h / 2);
        CHECK(action && *action == route.first);
        CHECK(scene.jump_to_label(route.first));
        CHECK(next_line(scene));
        std::string script = scene.script_name();
        std::transform(script.begin(), script.end(), script.begin(), [](unsigned char c) { return char(std::toupper(c)); });
        CHECK(script == std::string(route.second) + ".MES");
        CHECK(!scene.visible_text().empty());
        scene.draw(-1);
        CHECK(std::count_if(scene.frame().begin(), scene.frame().end(), [](uint8_t byte) { return byte != 0; }) > 1280 * 720 * 2);
        for (int line = 1; line < 40; ++line) CHECK(next_line(scene));
        CHECK(scene.last_error().empty());
        scene.draw(-1);
        const auto frame = scene.frame();
        const auto text = scene.current_line();
        const auto path = root / (std::string(route.first) + ".dc4sav");
        CHECK(scene.save_state(path.string()));
        CHECK(next_line(scene));
        const auto following_text = scene.current_line();
        dc4scene::SceneRunner restored(data.string());
        restored.set_font(&font);
        CHECK(restored.load_state(path.string()));
        CHECK(restored.current_line() == text);
        restored.draw(-1); CHECK(restored.frame() == frame);
        CHECK(restored.set_sidebar_visible(true));
        const auto* save_action = restored.hit_test(1095, 95);
        CHECK(save_action && *save_action == ":ds");
        CHECK(restored.set_sidebar_visible(false));
        CHECK(next_line(restored)); CHECK(restored.current_line() == following_text);
        std::cout << "DC2DM route " << (failures == failures_before ? "passed: " : "FAILED: ") << route.first << '\n';
    }
}

void sakuramusubi_text_regressions(const fs::path& root) {
    const auto language = dc4::get_language();
    const auto decoder = dc4scene::g_sjis_decoder;
    dc4scene::g_sjis_decoder = [](const std::string& bytes) {
        std::u16string text(bytes.begin(), bytes.end());
        std::replace(text.begin(), text.end(), u'\u007f', u'\u001a');
        return text;
    };
    for (const auto mode : {dc4::Language::Japanese, dc4::Language::English, dc4::Language::Indonesian}) {
        dc4::set_language(mode);
        CHECK(dc4scene::sjis_to_utf16("Latin\x7f" "words") == u"Latin words");
        CHECK(dc4scene::sjis_to_utf16("literal\x1a" "control") == u"literal\u001acontrol");
    }
    dc4scene::g_sjis_decoder = decoder;
#ifdef ARISA32_TEST_CP932
    // dc4_sen20181220d.mes:0x1990 uses DEL between words and one authored LF.
    const std::string sentence = "Apparently, even people who barely knew each other turn into lovebirds\n"
        "  who act like soulmates once Shirakawa's through with them.";
    std::string patched = "\x81\x75" + sentence + "\x81\x76";
    std::replace(patched.begin(), patched.end(), ' ', '\x7f');
    const std::u16string expected = u"\u300cApparently, even people who barely knew each other turn into lovebirds\n"
        u"  who act like soulmates once Shirakawa's through with them.\u300d";
    const std::string japanese = "\x81\x75\x82\xa0\x82\xa2\x82\xa4\x81\x76";
    const auto data = root / "sakuramusubi";
    const auto script_path = data / "MES/text.mes";
    auto load_text = [&](dc4scene::SceneRunner& scene, const std::string& text) {
        Script script; script.bytes[11] = 0xAB;
        script.text(text); script.bytes.push_back(0);
        write_file(script_path, script.bytes);
        CHECK(scene.load_script(script_path.string()));
        CHECK(scene.advance_to_next_text());
    };
    for (const auto mode : {dc4::Language::Japanese, dc4::Language::English, dc4::Language::Indonesian}) {
        dc4::set_language(mode);
        dc4scene::SceneRunner scene(data.string());
        load_text(scene, patched);
        CHECK(scene.current_line() == patched && scene.visible_text() == expected);
        CHECK(scene.visible_text_length() == expected.size() - 1);
        load_text(scene, japanese);
        CHECK(scene.visible_text() == u"\u300c\u3042\u3044\u3046\u300d");
        load_text(scene, "Selamat\xa5pagi.");
        CHECK(scene.visible_text() == u"Selamat pagi.");
    }
    dc4scene::FontRenderer font;
    const auto font_path = fs::path(__FILE__).parent_path().parent_path() /
        "android/app/src/main/assets/fonts/MSGOTHIC.TTC";
    CHECK(font.load(font_path.string(), 2, 20, false));
    auto render = [&](const std::string& text) {
        dc4scene::SceneRunner scene(data.string()); scene.set_font(&font);
        load_text(scene, text); scene.draw(-1);
        return scene.frame();
    };
    dc4::set_language(dc4::Language::English);
    std::string supported_spaces = patched;
    std::replace(supported_spaces.begin(), supported_spaces.end(), '\x7f', '\xa5');
    CHECK(render(patched) == render(supported_spaces));
    size_t fit = 0;
    while (font.text_width(u"\u300c" + std::u16string(fit + 1, u'W'), 20) <= 750) ++fit;
    const std::string unbroken(fit + 10, 'W');
    CHECK(render("\x81\x75" + unbroken + "\x81\x76") ==
        render("\x81\x75" + unbroken.substr(0, fit) + "\n" + unbroken.substr(fit) + "\x81\x76"));
    std::string latin_prefix;
    while (font.text_width(std::u16string(latin_prefix.size() + 1, u'W') + u"(", 20) <= 750)
        latin_prefix += 'W';
    CHECK(render(latin_prefix + "(WWW)") == render(latin_prefix + "\n(WWW)"));
    dc4::set_language(dc4::Language::Japanese);
    std::string japanese_prefix;
    for (int i = 0; i < 29; ++i) japanese_prefix += "\x82\xa0";
    CHECK(render(japanese_prefix + japanese) == render(japanese_prefix + "\n" + japanese));
#endif
    dc4::set_language(language);
}

void dalsegno_game_regressions(const fs::path& data) {
    dc4scene::FontRenderer font;
    font.load("C:/Windows/Fonts/msgothic.ttc", 0, 22);
    dc4scene::SceneRunner scene(data.string());
    scene.set_font(&font);
    scene.set_use_system_menu(false);
    CHECK(scene.load_sheets((data / "MES/start.mes").string()));
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    const std::vector<std::string> toolbar{":n", ":t", ":rapid", ":auto", ":qs", ":ql",
        ":backlog", ":ds", ":dl", ":option", ":clear"};
    CHECK(scene.buttons().size() == toolbar.size());
    for (const auto& action : toolbar) {
        CHECK(std::any_of(scene.buttons().begin(), scene.buttons().end(), [&](const auto& b) {
            const auto* hit = scene.hit_test(b.x + b.w / 2, b.y + b.h / 2);
            return b.action == action && !hit;
        }));
    }
    CHECK(scene.load_script((data / "MES/main.mes").string()));
    CHECK(scene.variable(100, 105) == 0);
    CHECK(scene.variable(99, 225) == 100);
    CHECK(scene.variable(99, 7) == 80);
    scene.advance_to_next_text();
    CHECK(scene.last_error().empty());
    const std::vector<std::string> title{"sce_start", "qload", "load", "extra", "config", "end"};
    CHECK(scene.buttons().size() == title.size());
    for (const auto& action : title)
        CHECK(std::any_of(scene.buttons().begin(), scene.buttons().end(), [&](const auto& b) { return b.action == action; }));
    scene.set_variable(100, 105, 1);
    CHECK(scene.load_script((data / "MES/main.mes").string()));
    scene.advance_to_next_text();
    CHECK(scene.buttons().size() == title.size() + 1);
    CHECK(std::any_of(scene.buttons().begin(), scene.buttons().end(), [](const auto& b) { return b.action == "ds"; }));

    size_t sliders_checked = 0;
    bool master_checked = false;
    for (int tab = 0; tab < 5; ++tab) {
        scene.set_variable(100, 54, tab);
        CHECK(scene.load_script((data / "MES/config.mes").string()));
        scene.advance_to_next_text();
        CHECK(scene.last_error().empty());
        for (const auto& b : scene.buttons()) {
            if (!b.is_slider) continue;
            CHECK(b.has_knob && b.knob[0].w > 0);
            CHECK(b.slider_count > 1 && b.slider_right > b.slider_left);
            if (b.slider_count <= 1 || b.slider_right <= b.slider_left) continue;
            const int y = b.y + b.h / 2;
            std::string action;
            CHECK(scene.handle_slider_touch(0, b.x + b.w / 2, y, &action));
            CHECK(action.empty());
            CHECK(scene.handle_slider_touch(2, b.slider_left - 40, y, &action));
            CHECK(scene.variable(b.slider_bank, b.slider_index) == 0);
            scene.draw(-1);
            const auto minimum_frame = scene.frame();
            CHECK(scene.handle_slider_touch(2, b.slider_right + 40, y, &action));
            CHECK(scene.variable(b.slider_bank, b.slider_index) == b.slider_count - 1);
            scene.draw(-1);
            CHECK(scene.frame() != minimum_frame);
            CHECK(scene.handle_slider_touch(1, b.slider_right, y, &action));
            CHECK(action == b.action);
            CHECK(!scene.handle_slider_touch(2, b.slider_left, y, &action));
            CHECK(scene.variable(b.slider_bank, b.slider_index) == b.slider_count - 1);
            master_checked = master_checked || (b.slider_bank == 99 && b.slider_index == 225);
            ++sliders_checked;
        }
    }
    CHECK(master_checked && sliders_checked > 0);
    const auto capture = [&](const std::string& name) {
        const char* directory = std::getenv("DS_UI_CAPTURE");
        if (!directory) return;
        scene.draw(-1);
        std::ofstream out(fs::path(directory) / (name + ".ppm"), std::ios::binary);
        out << "P6\n1280 720\n255\n";
        const auto& pixels = scene.frame();
        for (size_t i = 0; i < pixels.size(); i += 4)
            out.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
        CHECK(bool(out));
    };
    const auto open = [&](const std::string& script, int tab = 0) {
        scene.set_variable(100, 54, tab);
        CHECK(scene.load_script((data / "MES" / (script + ".mes")).string()));
        scene.advance_to_next_text();
        if (!scene.last_error().empty()) std::cout << "Open " << script << ": " << scene.last_error() << '\n';
        CHECK(scene.last_error().empty());
    };
    const auto settle = [&] {
        for (int i = 0; scene.waiting_for_time() && i < 20; ++i) {
            scene.update(2000);
            if (scene.script_ready()) scene.advance_to_next_text();
        }
        CHECK(scene.last_error().empty());
    };
    const auto click = [&](const std::string& target) {
        const auto button = std::find_if(scene.buttons().begin(), scene.buttons().end(),
            [&](const auto& b) { return b.action == target; });
        CHECK(button != scene.buttons().end());
        if (button == scene.buttons().end()) return;
        const auto* hit = scene.hit_test(button->x + button->w / 2, button->y + button->h / 2);
        CHECK(hit && *hit == target);
        CHECK(scene.jump_to_label(target));
        scene.advance_to_next_text();
        if (!scene.last_error().empty()) std::cout << "Click " << target << ": " << scene.last_error() << '\n';
        CHECK(scene.last_error().empty());
    };
    open("main");
    scene.set_pointer(-1, -1, false);
    capture("title-idle");
    scene.draw(-1); const auto idle = scene.frame();
    const auto config = std::find_if(scene.buttons().begin(), scene.buttons().end(),
        [](const auto& b) { return b.action == "config"; });
    CHECK(config != scene.buttons().end());
    if (config != scene.buttons().end()) {
        scene.set_pointer(config->x + 10, config->y + 10, false);
        scene.draw(-1); CHECK(scene.frame() != idle);
        capture("title-hover");
    }
    click("config");
    CHECK(fs::path(scene.script_name()).stem().string() == "CONFIG");
    CHECK(scene.current_line().empty());
    capture("config-system");
    for (int tab = 0; tab < 5; ++tab) {
        open("config", tab);
        CHECK(scene.current_line().empty());
        capture("config-tab-" + std::to_string(tab));
        std::cout << "CONFIG tab " << tab << ':';
        for (const auto& b : scene.buttons()) if (!b.is_slider) std::cout << ' ' << b.action;
        std::cout << '\n';
    }
    size_t config_actions_checked = 0;
    for (int tab = 0; tab < 5; ++tab) {
        open("config", tab);
        std::vector<std::string> actions;
        for (const auto& b : scene.buttons())
            if (!b.is_slider && !b.action.empty() && b.action != "init") actions.push_back(b.action);
        for (const auto& action : actions) {
            open("config", tab);
            click(action); settle();
            std::cout << "CONFIG click " << tab << ' ' << action << " -> " << scene.script_name() << '\n';
            ++config_actions_checked;
        }
    }
    open("main"); click("extra"); settle();
    capture("extra");
    std::vector<std::string> extra_actions;
    for (const auto& b : scene.buttons()) extra_actions.push_back(b.action);
    for (const auto& action : extra_actions) {
        open("main"); click("extra"); settle();
        click(action); settle();
        capture("extra-" + action);
        std::cout << "EXTRA click " << action << " -> " << scene.script_name() << '\n';
    }
    open("main"); click("load"); settle();
    capture("load");
    std::cout << "LOAD actions:";
    for (const auto& b : scene.buttons()) std::cout << ' ' << b.action;
    std::cout << '\n';
    open("config", 1);
    scene.set_animation_enabled(true);
    scene.set_variable(99, 26, 0);
    scene.draw(-1); const auto first_preview = scene.frame();
    scene.update(900); scene.draw(-1);
    CHECK(scene.frame() != first_preview);
    capture("config-preview");
    scene.set_variable(99, 26, 11);
    scene.draw(-1); const auto fastest_preview = scene.frame();
    scene.update(500); scene.draw(-1);
    CHECK(scene.frame() == fastest_preview);
    scene.set_variable(100, 49, 0);
    scene.draw(-1); const auto transparent = scene.frame();
    scene.set_variable(100, 49, 100);
    scene.draw(-1); CHECK(scene.frame() != transparent);
    capture("config-opacity");
    scene.set_animation_enabled(false);
    scene.set_variable(99, 7, 23);
    click("init");
    CHECK(scene.variable(99, 7) == 23);
    CHECK(scene.waiting_for_time());
    CHECK(!scene.hit_test(440, 12));
    CHECK(!scene.jump_to_label("menu1"));
    CHECK(!scene.handle_slider_touch(0, 120, 200));
    CHECK(!scene.advance_to_next_text());
    capture("default-confirmation");
    CHECK(scene.dalsegno_back_action() == "not_def");
    CHECK(scene.jump_to_label(scene.dalsegno_back_action()));
    scene.advance_to_next_text();
    CHECK(scene.variable(99, 7) == 23);
    click("init");
    const auto* yes = scene.hit_test(500, 270);
    CHECK(yes && *yes == "do_def");
    CHECK(scene.jump_to_label("do_def"));
    scene.advance_to_next_text();
    CHECK(scene.variable(99, 7) == 80);
    CHECK(scene.variable(100, 49) == 80);
    CHECK(scene.variable(94, 0) == 100);
    CHECK(scene.variable(100, 105) == 1);
    CHECK(scene.last_error().empty());
    using UiKey = dc4scene::SceneRunner::UiKey;
    std::string selected;
    scene.set_pointer(-1, -1, false);
    CHECK(scene.handle_dalsegno_key(UiKey::Next, &selected));
    CHECK(scene.handle_dalsegno_key(UiKey::Activate, &selected));
    CHECK(!selected.empty());
    const auto back = scene.dalsegno_back_action();
    CHECK(back == "retchk");
    CHECK(scene.jump_to_label(back)); scene.advance_to_next_text();
    CHECK(scene.script_name() == "main.mes" || scene.script_name() == "MAIN.mes");
    open("DS_1129B_CM");
    scene.set_animation_enabled(false);
    for (int i = 0; i < 100 && !scene.dalsegno_name_pending(); ++i) scene.advance_to_next_text();
    CHECK(scene.dalsegno_name_pending());
    CHECK(!scene.advance_to_next_text());
    CHECK(!scene.set_sidebar_visible(true));
    CHECK(!scene.set_dalsegno_name("", "Adam"));
    CHECK(!scene.set_dalsegno_name("Budi", ""));
    CHECK(!scene.set_dalsegno_name("Budi", "A$dam"));
    CHECK(!scene.set_dalsegno_name("Budi", std::string(33, 'a')));
    CHECK(scene.set_dalsegno_name("Budi", "Adam"));
    capture("name-custom");
    CHECK(scene.handle_dalsegno_key(UiKey::Next, &selected));
    CHECK(scene.handle_dalsegno_key(UiKey::Activate, &selected));
    CHECK(selected == ":namefamily");
    CHECK(scene.handle_dalsegno_action(":nameconfirm"));
    CHECK(scene.dalsegno_name_confirming());
    CHECK(!scene.set_dalsegno_name("Other", "Other"));
    CHECK(scene.dalsegno_back_action() == ":nameno");
    CHECK(scene.handle_dalsegno_action(":nameno"));
    CHECK(scene.dalsegno_name_pending() && !scene.dalsegno_name_confirming());
    CHECK(scene.dalsegno_given_name() == "Adam");
    CHECK(scene.handle_dalsegno_action(":namedefault"));
    CHECK(scene.dalsegno_family_name() == "Takamura" && scene.dalsegno_given_name() == "Atsuya");
    CHECK(scene.set_dalsegno_name("Budi", "Adam"));
    CHECK(scene.handle_dalsegno_action(":nameconfirm"));
    capture("name-confirmation");
    CHECK(scene.handle_dalsegno_action(":nameyes"));
    CHECK(!scene.dalsegno_name_pending());
    CHECK(scene.speaker() == "Adam");
    CHECK(scene.buttons().size() == toolbar.size());
    for (const auto& button : scene.buttons()) {
        const auto* hit = scene.hit_test(button.x + button.w / 2, button.y + button.h / 2);
        CHECK(hit && *hit == button.action);
    }
    scene.set_taskbar_visible(false);
    CHECK(!scene.hit_test(1074, 588));
    CHECK(scene.hit_test(1260, 588) && *scene.hit_test(1260, 588) == ":n");
    scene.set_taskbar_visible(true);
    scene.set_message_visible(false);
    CHECK(!scene.hit_test(1224, 588));
    scene.set_message_visible(true);
    const auto story_line = scene.current_line();
    const auto story_speaker = scene.speaker();
    const auto story_script = scene.script_name();
    CHECK(scene.set_sidebar_visible(true));
    capture("upper-menu");
    for (const auto& hit : std::vector<std::pair<int, std::string>>{
            {100, ":ds"}, {300, ":dl"}, {500, ":option"}, {700, ":aawin_size"}, {900, ":aatitle"}, {1100, ":sidebarclose"}}) {
        const auto* target = scene.hit_test(hit.first, 20);
        CHECK(target && *target == hit.second);
    }
    CHECK(!scene.advance_to_next_text());
    CHECK(scene.dalsegno_back_action() == ":sidebarclose");
    CHECK(scene.handle_dalsegno_action(":sidebarclose"));
    CHECK(scene.current_line() == story_line);
    CHECK(scene.open_dalsegno_config());
    click("init");
    CHECK(!scene.resume_dalsegno_config());
    CHECK(scene.jump_to_label(scene.dalsegno_back_action())); scene.advance_to_next_text();
    CHECK(scene.current_line().empty());
    scene.set_variable(99, 7, 31); scene.set_variable(100, 49, 47);
    CHECK(scene.resume_dalsegno_config());
    CHECK(scene.current_line() == story_line && scene.speaker() == story_speaker && scene.script_name() == story_script);
    CHECK(scene.variable(99, 7) == 31 && scene.variable(100, 49) == 47);
    std::vector<uint8_t> personal_save;
    std::string personal_error;
    CHECK(scene.capture_state(&personal_save, &personal_error));
    dc4scene::SceneRunner restored(data.string());
    restored.set_font(&font); restored.set_use_system_menu(false);
    CHECK(restored.restore_state(personal_save, &personal_error));
    if (!personal_error.empty()) std::cerr << "Personal restore: " << personal_error << '\n';
    CHECK(restored.current_line() == story_line && restored.speaker() == "Adam");
    scene.draw(-1);
    restored.draw(-1);
    CHECK(scene.frame() == restored.frame());
    int name_ink = 0;
    for (int y = 576; y < 597; ++y) for (int x = 300; x < 350; ++x) {
        const size_t pixel = (size_t(y) * 1280 + x) * 4;
        const auto& frame = scene.frame();
        if (frame[pixel] > 220 && frame[pixel + 1] > 220 && frame[pixel + 2] > 220) ++name_ink;
    }
    CHECK(name_ink > 20);
    capture("name-story-return");
    dc4ui::LogScreen log;
    CHECK(log.load(data.string()));
    CHECK(log.visible_rows() == 5 && log.row_pitch() == 125);
    std::vector<dc4ui::LogRow> rows;
    for (int i = 0; i < 12; ++i) {
        rows.push_back(dc4ui::capture_log_row(scene,i));
        scene.advance_to_next_text();
    }
    CHECK(rows.front().name == u"Adam" && !rows.front().snapshot.empty());
    CHECK(log.last_scroll(rows.size()) == 7);
    CHECK(log.thumb_scroll(-100,rows.size()) == 0);
    CHECK(log.thumb_scroll(93,rows.size()) == 0);
    CHECK(log.thumb_scroll(387,rows.size()) == 4);
    CHECK(log.thumb_scroll(681,rows.size()) == 7);
    CHECK(log.thumb_scroll(1000,rows.size()) == 7);
    CHECK(!log.thumb_hit(1127,200,0,5));
    CHECK(log.thumb_hit(1127,200,0,rows.size()));
    CHECK(!log.checkbox_hit(340,50));
    CHECK(log.back_hit(1235,670));
    for (int slot = 0; slot < 5; ++slot) {
        CHECK(log.jump_hit(70,130 + slot*125,3,rows.size()) == 3 + slot);
        CHECK(log.voice_hit(230,130 + slot*125,3,rows.size()) == 3 + slot);
    }
    CHECK(log.jump_hit(70,50,3,rows.size()) == -1);
    std::vector<uint8_t> log_frame(size_t(1280)*720*4,0);
    log.draw(rows,0,false,-1,-1,font,&log_frame);
    const auto first_log = log_frame;
    log.draw(rows,7,false,1127,681,font,&log_frame);
    CHECK(first_log != log_frame);
    if (const char* directory = std::getenv("DS_UI_CAPTURE")) {
        std::ofstream out(fs::path(directory)/"backlog-five-rows.ppm",std::ios::binary);
        out << "P6\n1280 720\n255\n";
        for (size_t i = 0; i < log_frame.size(); i += 4) out.write(reinterpret_cast<const char*>(log_frame.data()+i),3);
    }
    CHECK(restored.restore_state(rows[3].snapshot));
    CHECK(dc4ui::capture_log_row(restored,3).text == rows[3].text);

    bool voiced = false, multiple_bodies = false;
    for (int line = 0; line < 250 && !(voiced && multiple_bodies); ++line) {
        if (!scene.advance_to_next_text()) break;
        CHECK(scene.last_error().empty());
        if (!scene.last_voice().empty() && !voiced) {
            CHECK(dc4ui::capture_log_row(scene,line).voice == scene.last_voice());
            capture("story-first-voice"); voiced = true;
        }
        int bodies = 0;
        for (int body = 0; body < 4; ++body) if (scene.sprite(body).visible && scene.sprite(body).img.valid()) ++bodies;
        if (bodies >= 2 && !multiple_bodies) { capture("story-multiple-bodies"); multiple_bodies = true; }
    }
    CHECK(voiced && multiple_bodies);

    open("main"); click("end");
    CHECK(!scene.quit_requested());
    capture("end-confirmation");
    CHECK(scene.dalsegno_back_action() == "main");
    CHECK(scene.jump_to_label("main")); scene.advance_to_next_text();
    CHECK(!scene.quit_requested());
    click("end");
    CHECK(scene.jump_to_label("do_end")); scene.advance_to_next_text();
    CHECK(scene.quit_requested());
    CHECK(scene.last_error().empty());
    open("main"); scene.set_animation_enabled(true);
    click("end"); CHECK(scene.jump_to_label("do_end")); scene.advance_to_next_text();
    CHECK(scene.waiting_for_time() && !scene.quit_requested());
    scene.update(999); CHECK(!scene.script_ready());
    scene.update(1); CHECK(scene.script_ready());
    scene.advance_to_next_text(); CHECK(scene.quit_requested());
    std::cout << config_actions_checked << " CONFIG button actions checked\n";
    std::cout << "Dal Segno title gates, toolbar hit targets and " << sliders_checked << " slider drags checked\n";
}

void dalsegno_transition_regressions(const fs::path& data) {
    dc4scene::FontRenderer font;
    CHECK(font.load((data / "GRP/mplus-1c-heavy.ttf").string(), 0, 28));
    for (const bool automatic : {false, true}) {
    dc4scene::SceneRunner scene(data.string());
    scene.set_font(&font); scene.set_use_system_menu(false);
    scene.set_animation_enabled(true);
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    CHECK(scene.load_script((data / "MES/DS_1201A_CM.mes").string()));
    int last_wait = -1;
    scene.set_observer([&](const dc4::MesCommand& c, const std::string&) {
        if (c.op == 0x13 && c.kind == dc4::CmdKind::Param2) {
            last_wait = c.p1;
            std::cout << "Date WAIT " << int(c.p1) << ',' << int(c.p2) << '\n';
        }
    });
    if (automatic) {
        std::ifstream input(data / "savedata/DSAO01.dat", std::ios::binary);
        std::vector<uint8_t> save((std::istreambuf_iterator<char>(input)), {});
        CHECK(save.size() == 0x11AF8);
        if (save.size() != 0x11AF8) continue;
        CHECK(save[0x83C] == 0x5C && save[0x83D] == 1 && save[0x83E] == 0 && save[0x83F] == 0);
        std::fill(save.begin() + 8, save.begin() + 168, 0);
        const std::string script = "DS_1201A_CM";
        std::copy(script.begin(), script.end(), save.begin() + 8);
        CHECK(scene.restore_pc_save(save));
    } else scene.advance_to_next_text();
    for (int i = 0; i < 40 && last_wait != 0; ++i) {
        CHECK(scene.current_line().empty() && scene.waiting_for_time());
        scene.update(5000);
        if (scene.script_ready()) scene.advance_to_next_text();
    }
    CHECK(last_wait == 0 && scene.waiting_for_time() && scene.current_line().empty());
    CHECK(!scene.dalsegno_menu_active());
    CHECK(scene.last_error().empty());
    const auto toolbar = scene.buttons();
    CHECK(toolbar.size() == 11);
    for (const auto& b : toolbar) CHECK(!scene.hit_test(b.x + b.w / 2, b.y + b.h / 2));
    std::string action;
    CHECK(!scene.handle_dalsegno_key(dc4scene::SceneRunner::UiKey::Next, &action));
    scene.draw(-1); const auto date_frame = scene.frame();
    int cyan = 0, white = 0;
    for (int y = 544; y < 600; ++y) for (int x = 40; x < 384; ++x) {
        const size_t p = (size_t(y) * 1280 + x) * 4;
        cyan += date_frame[p] < 50 && date_frame[p+1] > 150 && date_frame[p+2] > 150;
        white += date_frame[p] > 240 && date_frame[p+1] > 240 && date_frame[p+2] > 240;
    }
    CHECK(cyan > 100 && white == 0);
    if (const char* directory = std::getenv("DS_UI_CAPTURE")) {
        std::ofstream out(fs::path(directory) / "date-1201.ppm", std::ios::binary);
        out << "P6\n1280 720\n255\n";
        for (size_t i = 0; i < date_frame.size(); i += 4)
            out.write(reinterpret_cast<const char*>(date_frame.data() + i), 3);
    }
    scene.update(60000); scene.draw(-1);
    CHECK(scene.waiting_for_time() && !scene.script_ready() && scene.frame() == date_frame);
    scene.finish_script_wait();
    CHECK(!scene.waiting_for_time());
    scene.advance_to_next_text();
    for (int i = 0; i < 40 && scene.current_line().empty(); ++i) {
        scene.update(5000);
        if (scene.script_ready()) scene.advance_to_next_text();
    }
    CHECK(scene.current_line() == " The sun's piercing rays were full of summer energy. ");
    CHECK(scene.last_error().empty() && !scene.waiting_for_time());
    scene.draw(-1);
    for (const auto& b : toolbar) {
        const auto* hit = scene.hit_test(b.x + b.w / 2, b.y + b.h / 2);
        CHECK(hit && *hit == b.action);
    }
    std::cout << "Dal Segno " << (automatic ? "automatic load" : "script entry")
              << " date origin, cyan alpha, hidden toolbar and click-to-dialogue checked\n";
    }
}

void dalsegno_music_regressions(const fs::path& data) {
    dc4::AudioEngine audio;
    dc4scene::FontRenderer font;
    CHECK(font.load((data / "GRP/mplus-1c-heavy.ttf").string(), 0, 28));
    dc4scene::SceneRunner scene(data.string());
    scene.set_audio(&audio,nullptr); scene.set_font(&font); scene.set_use_system_menu(false);
    scene.set_animation_enabled(false);
    CHECK(scene.load_script(dc4::resolve_asset((data / "MES/MUSIC.mes").string())));
    scene.advance_to_next_text();
    CHECK(scene.last_error().empty() && scene.dalsegno_music_active());
    CHECK(scene.dalsegno_music_titles().size() == 42);
    CHECK(scene.dalsegno_music_titles().front() == "Main Theme - A Beginning");
    CHECK(scene.dalsegno_music_titles().back() == "The Future Goes On");
    scene.draw(-1);
    for (int row = 0; row < 5; ++row) {
        const auto offset = size_t((305 + 64 * row) * 1280 + 600) * 4;
        const auto& frame = scene.frame();
        CHECK(frame[offset] == 130 && frame[offset + 1] == 208 && frame[offset + 2] == 234);
        CHECK(!std::equal(frame.begin() + offset, frame.begin() + offset + 3, frame.begin() + offset + 1280 * 4));
    }
    const auto click = [&](const std::string& action) {
        auto b = std::find_if(scene.buttons().begin(),scene.buttons().end(),[&](const auto& b) { return b.action == action; });
        CHECK(b != scene.buttons().end()); if (b == scene.buttons().end()) return;
        const auto* hit = scene.hit_test(b->x+b->w/2,b->y+b->h/2);
        CHECK(hit && *hit == action);
        if (!scene.handle_dalsegno_action(action)) { CHECK(scene.jump_to_label(action)); scene.advance_to_next_text(); }
        if (!scene.last_error().empty()) std::cerr << action << ": " << scene.last_error() << '\n';
        CHECK(scene.last_error().empty());
    };
    const auto scroll = [&](int offset) {
        CHECK(scene.handle_slider_touch(0,1135,255+offset*10));
        CHECK(scene.handle_slider_touch(1,1135,255+offset*10));
        CHECK(scene.dalsegno_music_scroll() == offset);
    };
    const auto capture = [&](const std::string& name) {
        scene.set_pointer(-1,-1,false); scene.draw(-1);
        if (const char* directory = std::getenv("DS_UI_CAPTURE")) {
            std::ofstream out(fs::path(directory)/(name+".ppm"),std::ios::binary);
            out << "P6\n1280 720\n255\n";
            for (size_t i=0;i<scene.frame().size();i+=4) out.write(reinterpret_cast<const char*>(scene.frame().data()+i),3);
        }
    };
    capture("music-idle");
    std::vector<int16_t> pcm(44100*2);
    for (int track=0;track<42;++track) {
        const int offset = std::min(track,36); scroll(offset);
        click(":dsmusic"+std::to_string(track-offset));
        CHECK(scene.dalsegno_music_track() == track);
        CHECK(audio.channel_playing(0) && audio.channel_duration_seconds(0) > 1);
        audio.seek_channel_fraction(0,.25); audio.render_pcm(pcm.data(),44100);
        CHECK(std::any_of(pcm.begin(),pcm.end(),[](int16_t sample) { return sample != 0; }));
        click("stop"); CHECK(!audio.channel_playing(0));
        click("play"); CHECK(audio.channel_playing(0));
        std::cout << "Music track " << track << " play/stop/restart passed\n";
    }
    capture("music-last-page");
    click("alloff");
    for (int i=0;i<42;++i) CHECK(!scene.dalsegno_music_checked(i));
    click("listplay"); CHECK(scene.variable(3,29) == 0);
    scroll(29); click("flag01"); click("flag03");
    CHECK(scene.dalsegno_music_checked(29) && scene.dalsegno_music_checked(31));
    click("listplay"); CHECK(scene.variable(3,29) == 1);
    click("allloop"); click(":dsmusic0");
    CHECK(scene.variable(9,30) == 1 && scene.dalsegno_music_track() == 29);
    click("next"); CHECK(scene.dalsegno_music_track() == 31);
    click("next"); CHECK(scene.dalsegno_music_track() == 29);
    click("back"); CHECK(scene.dalsegno_music_track() == 31);
    audio.seek_channel_fraction(0,.999999); audio.render_pcm(pcm.data(),1024);
    CHECK(!audio.channel_playing(0)); scene.update(16);
    CHECK(audio.channel_playing(0) && scene.dalsegno_music_track() == 29);
    click("oneloop");
    audio.seek_channel_fraction(0,.999999); audio.render_pcm(pcm.data(),1024); scene.update(16);
    CHECK(audio.channel_playing(0) && scene.dalsegno_music_track() == 29);
    click("ramloop");
    for (int n=0;n<8;++n) { click("next"); CHECK(scene.dalsegno_music_track() == (n%2==0?31:29)); }
    click("allon"); for (int i=0;i<42;++i) CHECK(scene.dalsegno_music_checked(i));
    click("alloff"); CHECK(scene.variable(3,29) == 0);
    scene.set_variable(99,7,40); click("musicvol++"); CHECK(scene.variable(99,7) == 41 && audio.user_volume(dc4::AudioGroup::Bgm) == 41);
    click("musicvol--"); CHECK(audio.user_volume(dc4::AudioGroup::Bgm) == 40);
    scene.set_variable(99,207,40); click("movievol++"); CHECK(scene.variable(99,207) == 41);
    click("movievol--"); CHECK(scene.variable(99,207) == 40);
    for (int x : {398,794}) {
        CHECK(scene.handle_slider_touch(0,x,680)); CHECK(scene.handle_slider_touch(1,x+236,680));
        CHECK(scene.variable(99,x==398?7:207) == 99);
        CHECK(scene.handle_slider_touch(0,x+235,680)); CHECK(scene.handle_slider_touch(1,x-200,680));
        CHECK(scene.variable(99,x==398?7:207) == 0);
    }
    capture("music-muted");
    scene.set_variable(99,7,80); scene.set_variable(99,207,80); click("allon");
    capture("music-playlist");
    CHECK(scene.dalsegno_back_action() == "return"); click("return");
    CHECK(!scene.dalsegno_music_active());
}

void dalsegno_native_save_regressions(const fs::path& data) {
    auto read_file=[](const fs::path& path) {
        std::ifstream in(path,std::ios::binary);
        if (!in) throw std::runtime_error("missing native save fixture");
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)),{});
    };
    const auto root=fs::temp_directory_path()/"arisa32-dalsegno-video-20261121"/"native-save-tests";
    fs::create_directories(root);
    dc4scene::FontRenderer font;
    CHECK(font.load("C:/Windows/Fonts/arial.ttf",0,24));
    for (const auto& entry:fs::directory_iterator(data/"savedata")) {
        const auto filename=dc4::save_lower(entry.path().filename().string());
        if (filename.rfind("dsao",0)!=0 || entry.path().extension()!=".dat") continue;
        dc4scene::SceneRunner scene(data.string()); scene.set_font(&font);
        if (!scene.load_state(entry.path().string())) { std::cerr<<filename<<": "<<scene.last_error()<<'\n'; CHECK(false); continue; }
        for (int n=0;n<30 && scene.current_line().empty() && scene.waiting_for_time();++n) {
            scene.finish_script_wait(); scene.advance_to_next_text();
        }
        scene.draw(-1); const auto frame=scene.frame(); const auto line=scene.current_line();
        std::vector<uint8_t> native; std::string error;
        if (!scene.capture_pc_save(&native,&error)) { std::cerr<<filename<<" export: "<<error<<'\n'; CHECK(false); continue; }
        CHECK(native.size()==0x11AF8);
        CHECK(std::all_of(native.begin(),native.begin()+8,[](uint8_t b){return b==0;}));
        dc4scene::SceneRunner imported(data.string()); imported.set_font(&font);
        if (!imported.restore_pc_save(native,&error)) { std::cerr<<filename<<" reimport: "<<error<<'\n'; CHECK(false); continue; }
        imported.draw(-1); CHECK(imported.current_line()==line); CHECK(imported.frame()==frame);
        const auto target=root/"DSAO03.dat";
        CHECK(scene.save_state(target.string()));
        CHECK(fs::exists(root/"DSAO03.arisa.dat")); CHECK(fs::exists(root/"DSAO00.dat"));
        dc4scene::SceneRunner companion(data.string()); companion.set_font(&font);
        CHECK(companion.load_state(target.string())); companion.draw(-1); CHECK(companion.frame()==frame);
        const auto unchanged=companion.current_line(); auto damaged=native; damaged[0x844]=255; damaged[0x845]=255;
        CHECK(!companion.restore_pc_save(damaged,&error)); CHECK(companion.current_line()==unchanged);
        CHECK(!companion.restore_pc_save(std::vector<uint8_t>(native.begin(),native.end()-1),&error));
        companion.set_use_system_menu(false);
        CHECK(companion.open_dalsegno_config());
        for (int i = 0; i < 16; ++i) CHECK(!companion.sprite(i).visible);
        CHECK(companion.resume_dalsegno_config());
        companion.draw(-1); CHECK(companion.frame() == frame);
        CHECK(companion.load_script(dc4::resolve_asset((data/"MES/main.mes").string())));
        for (int i = 0; i < 16; ++i) CHECK(!companion.sprite(i).visible);
        companion.advance_to_next_text(); companion.draw(-1);
        std::cout<<filename<<" PC/Arisa round trip checked\n";
    }
    dc4scene::SceneRunner profile(data.string()); CHECK(profile.load_script((data/"MES/main.mes").string()));
    std::string error;
    CHECK(profile.load_dalsegno_system((data/"savedata/system.dat").string(),&error));
    profile.set_variable(99,7,23); profile.set_variable(99,207,37);
    profile.set_variable(94,2,0); profile.set_variable(95,2,0); profile.set_variable(100,105,1);
    CHECK(profile.save_dalsegno_profile(root.string(),&error));
    dc4scene::SceneRunner restored(data.string()); CHECK(restored.load_script((data/"MES/main.mes").string()));
    CHECK(restored.load_dalsegno_profile((root/"system-profile.dat").string(),&error));
    CHECK(restored.variable(99,7)==23 && restored.variable(99,207)==37);
    CHECK(restored.variable(94,2)==0 && restored.variable(95,2)==0 && restored.variable(100,105)==1);
    CHECK(restored.load_dalsegno_system((root/"system.dat").string(),&error));
    CHECK(restored.variable(99,7)==23 && restored.variable(99,207)==37);
    const auto system=read_file(root/"system.dat"), original=read_file(data/"savedata/system.dat");
    CHECK(system.size()==0x4D18);
    for (int i=0;i<=50;++i) CHECK(std::equal(system.begin()+0x4528+i*40,system.begin()+0x4548+i*40,original.begin()+0x4528+i*40));
    auto damaged=read_file(root/"system-profile.dat"); damaged.resize(20); write_file(root/"profile-bad.dat",damaged);
    CHECK(!restored.load_dalsegno_profile((root/"profile-bad.dat").string(),&error)); CHECK(restored.variable(99,7)==23);
    std::cout<<"Dal Segno settings and native system overlay checked\n";
}

void dalsegno_extras_regressions(const fs::path& data, const fs::path& legacy) {
    {
        dc4::AudioEngine mixer;
        dc4scene::SceneRunner restored(data.string());
        restored.set_audio(&mixer, nullptr);
        std::ifstream file(data / "savedata/DSAO03.dat", std::ios::binary);
        std::vector<uint8_t> quiet{std::istreambuf_iterator<char>(file), {}};
        CHECK(quiet.size() == 0x11AF8);
        if (quiet.size() == 0x11AF8) {
            std::fill(quiet.begin() + 0x7A8, quiet.begin() + 0x838, 0);
            auto shore = quiet;
            const std::string wave = "SE\\291.pcm";
            std::copy(wave.begin(), wave.end(), shore.begin() + 0x7A8);
            shore[0x828] = 1;
            CHECK(restored.restore_pc_save(shore) && mixer.channel_playing(2));
            CHECK(restored.restore_pc_save(quiet) && !mixer.channel_playing(2));
            CHECK(restored.restore_pc_save(shore) && mixer.channel_playing(2));
            CHECK(restored.open_dalsegno_title() && !mixer.channel_playing(2));
            CHECK(restored.restore_pc_save(shore) && mixer.channel_playing(2));
            CHECK(restored.load_script((data / "MES/SC_END.mes").string()) && !mixer.channel_playing(2));
        }
    }
    dc4scene::SceneRunner scene(data.string());
    dc4scene::FontRenderer font;
    CHECK(font.load((data / "GRP/mplus-1c-heavy.ttf").string(), 0, 28));
    scene.set_font(&font);
    scene.set_use_system_menu(false);
    scene.set_animation_enabled(false);
    const auto load = [&](const std::string& script) {
        CHECK(scene.load_script((data / "MES" / (script + ".mes")).string()));
        scene.advance_to_next_text();
        CHECK(scene.last_error().empty());
    };
    const auto click = [&](int x, int y, const std::string& expected) {
        const auto* hit = scene.hit_test(x, y);
        CHECK(hit && *hit == expected);
        if (!hit) return;
        const auto action = *hit;
        if (!scene.handle_dalsegno_action(action)) {
            CHECK(scene.jump_to_label(action));
            scene.advance_to_next_text();
        }
        CHECK(scene.last_error().empty());
    };
    const auto on_script = [&](const std::string& script) {
        return dc4::save_lower(scene.script_name()) == script + ".mes";
    };
    const auto run_until = [&](const auto& ready, int limit) {
        for (int step = 0; step < limit && !ready() && scene.last_error().empty(); ++step) {
            if (scene.waiting_for_choice()) CHECK(scene.choose(0));
            if (!scene.pending_movie().empty()) scene.finish_movie();
            scene.update(250);
            if (scene.waiting_for_time()) scene.finish_script_wait();
            scene.advance_to_next_text();
        }
        if (!ready()) std::cerr << scene.script_name() << ':' << scene.script_position()
            << " wait=" << scene.waiting_for_time() << " ended=" << scene.scene_ended()
            << " line=" << scene.current_line() << ' ' << scene.last_error() << '\n';
        CHECK(ready());
    };

    scene.set_variable(3, 5, 5);
    load("sce_cm");
    CHECK(!scene.hit_test(455, 190) && !scene.variable(98, 219));
    scene.draw(-1);
    const auto locked = scene.frame();
    load("cg_hm");
    CHECK(!scene.hit_test(500, 180) && !scene.variable(97, 274));
    CHECK(scene.handle_dalsegno_action("cg274") && !scene.dalsegno_gallery_active());

    if (!legacy.empty()) {
        std::ifstream history(legacy / "read-lines.txt");
        CHECK(bool(history));
        std::set<std::string> read_lines;
        for (std::string line; std::getline(history, line);) read_lines.insert(line);
        dc4scene::SceneRunner old(data.string());
        old.recover_dalsegno_progress(read_lines, "");
        CHECK(old.variable(98, 219));
        CHECK(!old.variable(98, 273));
        dc4::GameNames names;
        std::ifstream names_file(data / "GRP/NAMES.DAT", std::ios::binary);
        CHECK(dc4::decode_game_names({std::istreambuf_iterator<char>(names_file), {}}, &names));
        const auto cg = std::find_if(names.cg.begin(), names.cg.end(), [](const auto& name) {
            return dc4::save_lower(name) == "bg\\ev_io02i";
        });
        CHECK(cg != names.cg.end());
        dc4scene::SceneRunner old_slots(data.string());
        old_slots.recover_dalsegno_progress({}, legacy.string());
        CHECK(old_slots.variable(98, 219));
        if (cg != names.cg.end()) CHECK(old_slots.variable(97, uint16_t(cg - names.cg.begin())));
        CHECK(!old_slots.variable(98, 273));
    }

    CHECK(scene.load_dalsegno_system((data / "savedata/system.dat").string()));
    CHECK(scene.variable(98, 219) && scene.variable(97, 274));
    if (!legacy.empty()) {
        CHECK(scene.load_dalsegno_system((legacy / "system.dat").string()));
        CHECK(scene.load_dalsegno_profile((legacy / "system-profile.dat").string()));
        CHECK(scene.variable(98, 219) && scene.variable(97, 274));
    }
    load("sce_cm");
    scene.draw(-1);
    CHECK(scene.frame() != locked);
    click(455, 190, "sce219");
    CHECK(scene.dalsegno_confirmation_active() && !scene.dalsegno_replay_active());
    click(715, 270, "menu");
    CHECK(on_script("sce_cm") && !scene.dalsegno_confirmation_active());
    click(455, 190, "sce219");
    click(540, 270, "sce_set");
    run_until([&] { return !scene.current_line().empty(); }, 60);
    CHECK(on_script("ds_1129b_cm") && scene.dalsegno_replay_active());
    CHECK(!scene.save_load_allowed() && !scene.set_sidebar_visible(true));
    CHECK(scene.handle_dalsegno_action(":ds") && scene.handle_dalsegno_action(":dl"));
    const auto line = scene.current_line();
    CHECK(scene.handle_dalsegno_action(scene.dalsegno_back_action()));
    CHECK(scene.dalsegno_confirmation_active() && scene.dalsegno_back_action() == ":dsreplayno");
    CHECK(!scene.advance_to_next_text() && !scene.choose(0));
    click(715, 270, ":dsreplayno");
    CHECK(scene.current_line() == line && scene.dalsegno_replay_active());
    CHECK(scene.handle_dalsegno_action(scene.dalsegno_back_action()));
    click(540, 270, ":dsreplayyes");
    run_until([&] { return !scene.dalsegno_replay_active(); }, 60);
    CHECK(on_script("sce_cm") && scene.variable(3, 6) == 0);

    click(455, 190, "sce219");
    click(540, 270, "sce_set");
    run_until([&] { return !scene.dalsegno_replay_active(); }, 500);
    CHECK(on_script("sce_cm") && scene.variable(3, 6) == 0);

    scene.set_variable(98, 231, 1);
    click(870, 656, "page++");
    CHECK(scene.variable(3, 6) == 1);
    click(455, 190, "sce231");
    click(540, 270, "sce_set");
    run_until([&] { return !scene.current_line().empty(); }, 60);
    CHECK(scene.handle_dalsegno_action(scene.dalsegno_back_action()));
    click(540, 270, ":dsreplayyes");
    run_until([&] { return !scene.dalsegno_replay_active(); }, 60);
    CHECK(on_script("sce_cm") && scene.variable(3, 6) == 1);
    const auto* restored_tile = scene.hit_test(455, 190);
    CHECK(restored_tile && *restored_tile == "sce231");

    CHECK(scene.jump_to_label(scene.dalsegno_back_action()));
    run_until([&] { return on_script("main"); }, 60);
    const auto* scenario_button = scene.hit_test(475, 704);
    CHECK(scenario_button && *scenario_button == "scemode");

    for (int id = 274; id <= 414; ++id) scene.set_variable(97, id, id == 274 || id == 276 || id == 284);
    load("cg_hm");
    scene.draw(-1);
    const auto menu = scene.frame();
    click(500, 180, "cg274");
    CHECK(scene.dalsegno_gallery_active());
    const auto first_revision = scene.dalsegno_gallery_revision();
    const auto first = scene.dalsegno_gallery_frame(1920, 720);
    CHECK(scene.dalsegno_gallery_revision() == first_revision);
    CHECK(first.size() == 1920 * 720 * 4);
    if (!first.empty()) {
        const auto alpha_black = [](const auto& frame, int x, int y) {
            const auto pixel = frame.data() + (y * 1920 + x) * 4;
            return pixel[0] == 0 && pixel[1] == 0 && pixel[2] == 0 && pixel[3] == 255;
        };
        CHECK(alpha_black(first, 0, 360) && alpha_black(first, 1919, 360));
    }
    click(-1, -1, ":dscgnext");
    const auto second = scene.dalsegno_gallery_frame(1920, 720);
    CHECK(second != first && scene.dalsegno_gallery_revision() == first_revision + 1);
    click(900, 360, ":dscgnext");
    const auto third = scene.dalsegno_gallery_frame(1920, 720);
    CHECK(third != first && third != second && scene.dalsegno_gallery_revision() == first_revision + 2);
    click(900, 360, ":dscgnext");
    CHECK(scene.dalsegno_gallery_frame(1920, 720) == first);
    CHECK(scene.dalsegno_gallery_revision() == first_revision + 3);
    CHECK(scene.handle_dalsegno_action(scene.dalsegno_back_action()));
    scene.draw(-1);
    CHECK(!scene.dalsegno_gallery_active() && on_script("cg_hm") && scene.frame() == menu);

    scene.set_variable(97, 276, 0);
    scene.set_variable(97, 284, 0);
    click(500, 180, "cg274");
    CHECK(scene.dalsegno_gallery_active());
    const auto only_revision = scene.dalsegno_gallery_revision();
    click(900, 360, ":dscgnext");
    CHECK(scene.dalsegno_gallery_frame(1920, 720) == first);
    CHECK(scene.dalsegno_gallery_revision() == only_revision);

    CHECK(scene.handle_dalsegno_action(scene.dalsegno_back_action()));
    CHECK(scene.load_script((data / "MES/DS_1130D_CM.mes").string(), "new"));
    run_until([&] { return scene.current_line().find("prospects for a peaceful life") != std::string::npos; }, 250);
    scene.set_animation_enabled(true);
    scene.set_variable(99, 13, 0);
    scene.set_variable(99, 223, 0);
    scene.set_variable(99, 242, 0);
    run_until([&] { return on_script("ds_1201a_cm") && scene.script_position() == 2147; }, 60);
    CHECK(scene.waiting_for_time() && scene.current_line().empty() && !scene.dalsegno_menu_active());
    CHECK(!scene.hit_test(870, 655));
    scene.finish_script_wait();
    run_until([&] { return !scene.current_line().empty(); }, 30);
    CHECK(scene.current_line().find("sun's piercing rays") != std::string::npos);
}

void dalsegno_character_overlays(const fs::path& root) {
    const auto data = root / "dalsegno-character-overlays";
    const std::vector<uint8_t> header{0,0,0,0,0x9A,0x9F,0};
    Script ui;
    ui.bytes = header;
    ui.bytes.push_back(0x3B);
    ui.bytes.push_back(3);
    const std::string atlas = "SYSTEM\\EFFCHARCOUNTER";
    ui.bytes.insert(ui.bytes.end(), atlas.begin(), atlas.end());
    ui.bytes.push_back(0);
    ui.words(0x7F,12,559,0,0);
    ui.bytes.push_back(0);
    write_file(data / "MES/start.mes", ui.bytes);
    write_image(data / "GRP/SYSTEM/EFFCHARCOUNTER.CRX",320,320);
    write_image(data / "GRP/BST/HM_TEST.CRX",64,36);
    write_image(data / "GRP/BST/AM_TEST.CRX",64,36);
    write_image(data / "GRP/FACE/AM_TEST.CRX",8,8);

    Script scenario;
    scenario.bytes = header;
    auto load = [&](uint8_t slot, const std::string& asset) {
        scenario.bytes.push_back(0x3A);
        scenario.string(slot, asset);
    };
    auto line = [&](const std::string& value) {
        scenario.bytes.push_back(0x61);
        for (unsigned char ch : value) scenario.bytes.push_back(uint8_t(ch - 0x20));
        scenario.bytes.insert(scenario.bytes.end(), {0,0x06,0,0});
    };
    scenario.words(0x7E,200,25,0,0);
    load(2,"BST\\HM_TEST");
    load(23,"FACE\\AM_TEST");
    line("HIMARI");
    load(2,"BST\\AM_TEST");
    scenario.string(0x5C,"-");
    line("AME");
    scenario.bytes.push_back(0);
    const auto script = data / "MES/main.mes";
    write_file(script, scenario.bytes);
    auto marker = header;
    marker.push_back(0);
    write_file(data / "MES/DS_1129B_CM.mes", marker);

    dc4scene::SceneRunner scene(data.string());
    scene.set_animation_enabled(true);
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    CHECK(scene.load_script(script.string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "HIMARI");
    scene.set_variable(8, 0, 12);
    scene.set_variable(8, 99, 1);
    scene.draw(-1);
    auto pixel = [&](int x, int y, int color) { return scene.frame()[(y * 1280 + x) * 4 + color]; };
    CHECK(pixel(12,559,0) == 240 && pixel(20,559,0) == 0);
    CHECK(pixel(216,113,0) == 240 && pixel(248,113,0) == 240);
    CHECK(pixel(216,113,2) == 40);
    scene.update(850);
    scene.draw(-1);
    CHECK(pixel(216,113,2) == 240 && !scene.animating());
    scene.set_variable(8, 99, 0);
    scene.draw(-1);
    CHECK(pixel(216,113,0) == 0);
    scene.set_variable(8, 99, 1);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "AME");
    scene.draw(-1);
    CHECK(pixel(216,113,0) == 0 && pixel(12,559,0) == 0);
}

void dalsegno_identity_regressions(const fs::path& root) {
    const auto data = root / "renamed/MES";
    const std::vector<uint8_t> script{0,0,0,0,0x9A,0x9F,0,0};
    write_file(data / "main.mes", script);
    dc4scene::SceneRunner unverified(data.parent_path().string());
    CHECK(!unverified.load_script((data / "main.mes").string()));
    CHECK(unverified.last_error().find("verified") != std::string::npos);
    write_file(data / "DS_1129B_CM.mes", script);
    dc4scene::SceneRunner verified(data.parent_path().string());
    CHECK(verified.load_script((data / "main.mes").string()));
    write_file(data / "DSIF_0101.mes", script);
    dc4scene::SceneRunner future(data.parent_path().string());
    CHECK(!future.load_script((data / "main.mes").string()));
    CHECK(!future.load_ui_script((data / "main.mes").string()));
    CHECK(future.last_error().find("separate game profile") != std::string::npos);

    // Dedicated DSIF (0xA1A1) profile loads cleanly, isolates from 0x9F9A, and round-trips saves.
    const auto dsif_mes = root / "dsif-isolated/MES";
    const auto encode_text = [](const std::string& s) {
        std::vector<uint8_t> out;
        for (unsigned char c : s) out.push_back(uint8_t(c - 0x20));
        out.push_back(0);
        return out;
    };
    std::vector<uint8_t> dsif_script{0,0,0,0, 0xA1,0xA1,0x00};
    dsif_script.push_back(0x62); // SPEAKER
    for (uint8_t b : encode_text("$n")) dsif_script.push_back(b);
    dsif_script.push_back(0x63); // DIALOGUE
    for (uint8_t b : encode_text("Hello$DSIF")) dsif_script.push_back(b);
    dsif_script.push_back(0x0A); dsif_script.push_back(0); dsif_script.push_back(0); // WAIT_INPUT
    dsif_script.push_back(0x00); // END
    write_file(dsif_mes / "main.mes", dsif_script);
    CHECK(dc4::is_dalsegno_in_future_game(dsif_mes.parent_path().string()));
    CHECK(!dc4::is_dalsegno_game(dsif_mes.parent_path().string()));
    dc4scene::SceneRunner dsif_runner(dsif_mes.parent_path().string());
    CHECK(dsif_runner.load_script((dsif_mes / "main.mes").string()));
    CHECK(dsif_runner.advance_to_next_text());
    CHECK(dsif_runner.speaker() == "Atsuya");
    CHECK(dsif_runner.current_line() == "Hello DSIF");
    const auto dsif_saves = root / "dsif-saves";
    fs::create_directories(dsif_saves);
    const auto slot_path = dsif_saves / "DSIF03.dat";
    CHECK(dsif_runner.save_state(slot_path.string()));
    CHECK(fs::is_regular_file(slot_path));
    CHECK(fs::is_regular_file(dsif_saves / "DSIF00.dat"));
    CHECK(dsif_runner.save_dalsegno_profile(dsif_saves.string()));
    CHECK(fs::is_regular_file(dsif_saves / "system-profile.dat"));
    dc4scene::SceneRunner dsif_reloaded(dsif_mes.parent_path().string());
    CHECK(dsif_reloaded.load_script((dsif_mes / "main.mes").string()));
    CHECK(dsif_reloaded.load_dalsegno_profile((dsif_saves / "system-profile.dat").string()));
    CHECK(dsif_reloaded.load_state(slot_path.string()));
    CHECK(dsif_reloaded.current_line() == "Hello DSIF");
    // Cross-profile isolation: Dal Segno (0x9F9A) runner rejects 0xA1A1 script.
    CHECK(!verified.load_script((dsif_mes / "main.mes").string()));

    // DSIF intro animation (0x71 slide/fade + 0x23(255) snapshot), confirmation checkbox + bank 93, and 0x0F(2,0) exit cleanup.
    auto append_p2 = [](std::vector<uint8_t>& out, uint8_t op, uint8_t p1, uint8_t p2) {
        out.push_back(op); out.push_back(p1); out.push_back(p2);
    };
    auto append_ps = [](std::vector<uint8_t>& out, uint8_t op, uint8_t p1, const std::string& s) {
        out.push_back(op); out.push_back(p1);
        out.insert(out.end(), s.begin(), s.end()); out.push_back(0);
    };
    auto append_s = [](std::vector<uint8_t>& out, uint8_t op, const std::string& s) {
        out.push_back(op);
        out.insert(out.end(), s.begin(), s.end()); out.push_back(0);
    };
    auto append_w4 = [](std::vector<uint8_t>& out, uint8_t op, int16_t a, int16_t b, int16_t c, int16_t d) {
        out.push_back(op);
        for (int16_t v : {a, b, c, d}) {
            out.push_back(uint8_t(uint16_t(v) & 0xFF));
            out.push_back(uint8_t(uint16_t(v) >> 8));
        }
    };
    std::vector<uint8_t> dsif_ui{0,0,0,0, 0xA1,0xA1,0x00};
    // Intro: 0x70 + 0x6D + 0x71 animated chip, then wait(2,0), then 0x23(255,0) -> 0x0F(32,0)
    append_w4(dsif_ui, 0x70, 10, 20, 0, 0);
    append_w4(dsif_ui, 0x6D, 64, 64, 15, 1);
    append_w4(dsif_ui, 0x71, 0, 768, 0, 0);
    append_p2(dsif_ui, 0x14, 2, 0);
    append_p2(dsif_ui, 0x23, 255, 0);
    // Title menu button + confirmation prompt (0x6F message=0)
    append_s(dsif_ui, 0x45, "ask_end");
    append_w4(dsif_ui, 0x69, 100, 680, 200, 720);
    append_s(dsif_ui, 0x4E, "ask_end");
    append_ps(dsif_ui, 0x42, 0, "do_end");
    append_ps(dsif_ui, 0x42, 1, "ask_end");
    append_w4(dsif_ui, 0x6F, 292, 160, 0, 0);
    append_s(dsif_ui, 0x53, "");
    // Accept label: 0x15(2,0) waits for voice (no-op without audio device), 0x0F(2,0) clears menu buttons and fades to black
    append_s(dsif_ui, 0x45, "do_end");
    append_p2(dsif_ui, 0x15, 2, 0);
    append_p2(dsif_ui, 0x0F, 2, 0);
    append_p2(dsif_ui, 0x14, 5, 1);
    append_p2(dsif_ui, 0x10, 0, 0);
    dsif_ui.push_back(0x00);
    write_file(dsif_mes / "intro_test.mes", dsif_ui);

    dc4scene::SceneRunner dsif_anim(dsif_mes.parent_path().string());
    dsif_anim.set_animation_enabled(true);
    dsif_anim.set_variable(99, 10, 1);
    CHECK(dsif_anim.load_script((dsif_mes / "intro_test.mes").string()));
    dsif_anim.advance_to_next_text();
    // Paused at WAIT(2,0) while 0x71 chip is animating (550ms).
    CHECK(dsif_anim.animating());
    dsif_anim.update(600);
    CHECK(!dsif_anim.animating());
    // Advance into ask_end confirmation dialog.
    dsif_anim.advance_to_next_text();
    CHECK(dsif_anim.dalsegno_confirmation_active());
    const std::string* chk_hit = dsif_anim.hit_test(292 + 260, 160 + 150);
    CHECK(chk_hit && *chk_hit == ":dsconfirmdontask");
    // Check the box, then cancel (No -> ask_end): bank 93[0] must remain 0.
    CHECK(dsif_anim.handle_dalsegno_action(":dsconfirmdontask"));
    CHECK(dsif_anim.jump_to_label("ask_end"));
    CHECK(dsif_anim.variable(93, 0) == 0);
    dsif_anim.advance_to_next_text();
    CHECK(dsif_anim.dalsegno_confirmation_active());
    // Check the box, then accept (Yes -> do_end): bank 93[0] becomes 1, and 0x0F(2,0) clears buttons.
    CHECK(dsif_anim.handle_dalsegno_action(":dsconfirmdontask"));
    CHECK(dsif_anim.jump_to_label("do_end"));
    CHECK(dsif_anim.variable(93, 0) == 1);
    dsif_anim.advance_to_next_text();
    CHECK(dsif_anim.hit_test(150, 700) == nullptr);
    // Jumping back to ask_end with bank 93[0]==1 must auto-skip the modal straight into do_end.
    CHECK(dsif_anim.jump_to_label("ask_end"));
    dsif_anim.advance_to_next_text();
    CHECK(!dsif_anim.dalsegno_confirmation_active());
    dsif_anim.update(1200);
    dsif_anim.advance_to_next_text();
    CHECK(dsif_anim.quit_requested());
}

void dcpc_startup_regressions(const fs::path& root) {
    Script startup;
    startup.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
    startup.string(0x38, "movie");
    startup.string(0x36, "main");
    startup.bytes.push_back(0);
    write_file(root / "MES/start.mes", startup.bytes);

    Script title;
    title.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
    auto dialogue = [](Script& script, const std::string& line, uint8_t opcode = 0x4C) {
        script.bytes.push_back(opcode);
        for (unsigned char ch : line) script.bytes.push_back(uint8_t(ch ^ 0xFF));
        script.bytes.push_back(0);
    };
    const std::vector<uint8_t> voice_sample{'X','P','C','M',8,0,0,0,0,0,0,0,
        1,0,1,0,0x44,0xAC,0,0,0x44,0xAC,0,0,1,0,8,0,129,130,131,132,133,134,135,136};
    write_file(root / "VOICE/SYSTEM/NEM/SYSTEM01_N02.pcm", voice_sample);
    auto start_sample = voice_sample;
    start_sample[28] = 144;
    write_file(root / "VOICE/SYSTEM/SAK/SYSTEM02_S03.pcm", start_sample);
    title.string(0x32, "movie");
    title.string(0x39, "advdata\\op.mpg");
    title.string(0x35, "VOICE\\SYSTEM\\NEM\\SYSTEM01_N02.WAV");
    title.string(0x3C, "menu1");
    title.bytes.insert(title.bytes.end(), {0x12, 160, 0});
    title.string(0x39, "advdata\\op.mpg");
    title.string(0x32, "menu1");
    title.string(0x32, "menu0");
    dialogue(title, "TITLE");
    title.words(0x4F, 32, 32, 64, 64);
    title.string(0x3B, "start");
    title.string(0x3E, "VOICE\\SYSTEM\\SAK\\SYSTEM02_S03.WaV");
    title.bytes.insert(title.bytes.end(), {0x0A, 0, 0});
    title.string(0x32, "start");
    title.words(0x5B, 99, 249, 0, 0);
    title.bytes.insert(title.bytes.end(), {0x02, 1, 0, 0x0A, 2, 1});
    title.string(0x3B, "start");
    title.bytes.insert(title.bytes.end(), {0x1F, 1, 1});
    dialogue(title, "START");
    title.bytes.push_back(0);
    write_file(root / "MES/main.mes", title.bytes);

    CHECK(dc4::is_dcpc_game(root.string()));
    dc4::AudioEngine menu_mixer;
    dc4scene::SceneRunner scene(root.string());
    scene.set_audio(&menu_mixer, nullptr);
    scene.set_use_system_menu(false);
    scene.set_animation_enabled(true);
    CHECK(scene.load_script((root / "MES/start.mes").string()));
    CHECK(scene.save_format_version() == 0x2163);
    CHECK(!scene.advance_to_next_text());
    CHECK(scene.last_error().empty());
    CHECK(scene.pending_movie() == "op.mpg");
    CHECK(!scene.advance_to_next_text());
    scene.finish_movie();
    CHECK(scene.pending_movie().empty());
    CHECK(!scene.advance_to_next_text());
    CHECK(scene.waiting_for_time());
    CHECK(scene.voice_playing() && scene.last_voice().empty());
    std::array<int16_t, 16> voice_output{};
    menu_mixer.render_pcm(voice_output.data(), voice_output.size() / 2);
    CHECK(voice_output[0] > 0);
    scene.update(4000);
    CHECK(scene.script_ready());
    CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == "TITLE");
    CHECK(scene.pending_movie().empty());

    menu_mixer.stop_group(dc4::AudioGroup::Voice);
    scene.set_animation_enabled(false);
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    const auto* start = scene.hit_test(208, 48);
    CHECK(start && *start == "start" && !scene.voice_playing());
    scene.play_dcpc_button_voice(208, 48);
    CHECK(scene.voice_playing() && !scene.replay_voice());
    CHECK(scene.jump_to_label("start"));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time() && scene.last_error().empty());
    menu_mixer.render_pcm(voice_output.data(), voice_output.size() / 2);
    CHECK(voice_output[0] == 4096);
    scene.update(400);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "START");
    scene.set_animation_enabled(true);

    CHECK(scene.load_script((root / "MES/start.mes").string()));
    CHECK(!scene.advance_to_next_text() && scene.pending_movie() == "op.mpg");
    scene.finish_movie();
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.finish_script_wait();
    CHECK(scene.advance_to_next_text() && scene.current_line() == "TITLE");
    CHECK(scene.pending_movie().empty());

    CHECK(scene.open_dcpc_title());
    CHECK(scene.advance_to_next_text());
    CHECK(scene.current_line() == "TITLE");
    CHECK(scene.pending_movie().empty());

    Script chapter;
    chapter.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
    chapter.bytes.insert(chapter.bytes.end(), {0x1B, 0, 0});
    chapter.string(0x3B, "autoload");
    dialogue(chapter, "STORY");
    dialogue(chapter, "$n", 0x4B);
    dialogue(chapter, "$n, my name is $n.");
    dialogue(chapter, "Nemu", 0x4B);
    dialogue(chapter, "ROOM");
    dialogue(chapter, "Gadis dalam Mimpi", 0x4B);
    dialogue(chapter, "DREAM");
    chapter.string(0x32, "autoload");
    dialogue(chapter, "UNEXPECTED JUMP");
    chapter.bytes.push_back(0);
    const auto chapter_path = root / "MES/0224a_f00.mes";
    write_file(chapter_path, chapter.bytes);
    write_image(root / "GRP/SYSTEM/Messwin.CRX", 760, 224);
    const std::string given_name = "Seiji";
    std::vector<uint8_t> system_data(0x6D4);
    std::copy(given_name.begin(), given_name.end(), system_data.begin() + 0x5C);
    write_file(root / "system.dat", system_data);
    dc4scene::SceneRunner story(root.string());
    CHECK(story.load_ui_script((root / "MES/start.mes").string()));
    CHECK(story.show_message_window("SYSTEM/Messwin.CRX"));
    CHECK(story.load_script(chapter_path.string()));
    CHECK(story.advance_to_next_text());
    CHECK(story.speaker().empty());
    story.set_window_opacity(100);
    story.draw(-1);
    const auto red_at = [&](int x, int y) { return story.frame()[(y * dc4scene::kScreenW + x) * 4]; };
    CHECK(red_at(300, 450) == 0);
    CHECK(red_at(300, 480) == 240);
    CHECK(red_at(300, 540) == 240);

    dc4scene::SceneRunner legacy(root.string());
    const auto legacy_scenario = root / "MES/0223a_f02.mes";
    const auto legacy_save = (root / "slot2.dc4sav").string();
    write_file(legacy_scenario, chapter.bytes);
    CHECK(legacy.load_script(legacy_scenario.string()));
    CHECK(legacy.advance_to_next_text());
    CHECK(legacy.variable(9, 0) == 0 && legacy.variable(9, 1) == 0);
    CHECK(legacy.save_state(legacy_save));
    CHECK(dc4scene::read_dcpc_save_metadata(legacy_save).story_date == u"２月２３日（土）");
    legacy.set_variable(9, 0, 2);
    legacy.set_variable(9, 1, 24);
    legacy.set_variable(9, 2, 0);
    CHECK(legacy.save_state(legacy_save));
    CHECK(dc4scene::read_dcpc_save_metadata(legacy_save).story_date == u"２月２３日（土）");

    story.set_variable(9, 0, 2);
    story.set_variable(9, 1, 24);
    story.set_variable(9, 2, 0);
    story.set_variable(9, 20, 3);
    story.set_variable(99, 20, 0);
    const auto path = (root / "slot1.dc4sav").string();
    CHECK(story.save_state(path, 17));
    CHECK(story.variable(9, 20) == 3);
    const auto metadata = dc4scene::read_dcpc_save_metadata(path);
    CHECK(metadata.character_icon == 17);
    CHECK(metadata.story_date == u"２月２４日（日）");
    const bool loaded = scene.load_state(path);
    if (!loaded) std::cerr << scene.last_error() << '\n';
    CHECK(loaded);
    CHECK(scene.current_line() == "STORY");
    CHECK(scene.variable(9, 20) == 17 && scene.variable(9, 1) == 24);
    CHECK(scene.variable(99, 20) == 0);

    CHECK(story.advance_to_next_text());
    CHECK(story.speaker() == given_name);
    CHECK(story.current_line() == "Seiji, my name is Seiji.");
    CHECK(story.advance_to_next_text() && story.speaker() == "Nemu");
    dc4scene::FontRenderer font;
    if (font.load("C:/Windows/Fonts/msgothic.ttc", 0, 28)) {
        story.set_font(&font);
        auto name_left = [&] {
            for (int x = 160; x < 600; ++x)
                for (int y = 463; y < 504; ++y) {
                    const auto* pixel = &story.frame()[(y * dc4scene::kScreenW + x) * 4];
                    if (pixel[0] > 245 && pixel[1] > 245 && pixel[2] > 245) return x;
                }
            return -1;
        };
        story.draw(-1);
        CHECK(name_left() >= 302 && name_left() <= 309);
        CHECK(story.advance_to_next_text() && story.speaker() == "Gadis dalam Mimpi");
        story.draw(-1);
        CHECK(name_left() >= 196 && name_left() <= 204);

        Script wrapping;
        wrapping.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
        const std::string near_limit = std::string(36, 'A') + " keberadaanku";
        dialogue(wrapping, near_limit + " \\nNEXT");
        dialogue(wrapping, near_limit + "\nNEXT");
        const std::string overflow = near_limit.substr(1);
        dialogue(wrapping, overflow + " EXTRA");
        dialogue(wrapping, overflow + " \r\nEXTRA");
        dialogue(wrapping, "Betapa pun menyakitkannya keadaan ini, menjadi \r\n"
                           "orang biasa tentu akan jauh lebih baik--");
        dialogue(wrapping, std::string(48, 'W') + "Z\nNEXT");
        dialogue(wrapping, "FIRST\nSECOND\nTHIRD\nFOURTH\nFIFTH\nSIXTH");
        wrapping.bytes.push_back(0);
        const auto wrapping_path = root / "MES/wrapping.mes";
        write_file(wrapping_path, wrapping.bytes);
        const auto previous_language = dc4::get_language();
        dc4::set_language(dc4::Language::Indonesian);
        CHECK(story.load_script(wrapping_path.string()));
        CHECK(story.advance_to_next_text() && story.visible_text_length() == 54);
        story.draw(-1);
        const auto authored_lines = story.frame();
        story.draw(50);
        const auto first_row = story.frame();
        story.draw(49);
        CHECK(story.frame() == first_row);
        story.draw(51);
        CHECK(story.frame() != first_row);
        CHECK(story.advance_to_next_text() && story.visible_text_length() == 53);
        story.draw(-1);
        CHECK(story.frame() == authored_lines);
        CHECK(story.advance_to_next_text());
        story.draw(-1);
        const auto wrapped = story.frame();
        CHECK(story.advance_to_next_text());
        story.draw(-1);
        CHECK(story.frame() == wrapped);

        CHECK(story.advance_to_next_text());
        story.draw(-1);
        const auto row_has_text = [&](int row, int left) {
            const int baseline = (465 + 39 * row) * 6 / 5;
            for (int y = baseline - 30; y < baseline; ++y) {
                for (int x = left; x < 1000; ++x) {
                    const auto* pixel = &story.frame()[(y * dc4scene::kScreenW + x) * 4];
                    if (pixel[0] > 245 && pixel[1] > 245 && pixel[2] > 245) return true;
                }
            }
            return false;
        };
        CHECK(row_has_text(0, 885));
        CHECK(row_has_text(1, 230));
        CHECK(!row_has_text(2, 230));

        Script wrapping_ui;
        wrapping_ui.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
        wrapping_ui.words(0x4F, 720, 440, 792, 464);
        wrapping_ui.string(0x3B, ":close");
        wrapping_ui.bytes.push_back(0);
        const auto wrapping_ui_path = root / "MES/wrapping-ui.mes";
        write_file(wrapping_ui_path, wrapping_ui.bytes);
        CHECK(story.load_ui_script(wrapping_ui_path.string()));

        const auto changed = [&](const std::vector<uint8_t>& earlier, int left, int top,
                                 int right, int bottom) {
            for (int y = top; y < bottom; ++y) {
                for (int x = left; x < right; ++x) {
                    const size_t pos = (size_t(y) * dc4scene::kScreenW + x) * 4;
                    if (story.frame()[pos] != earlier[pos]) return true;
                }
            }
            return false;
        };

        CHECK(story.advance_to_next_text());
        story.draw(48);
        const auto without_last_glyph = story.frame();
        story.draw(49);
        const int close_x = 160 + 720 * 6 / 5;
        CHECK(changed(without_last_glyph, 975, 520, close_x, 566));
        CHECK(!changed(without_last_glyph, close_x, 520, 1070, 566));

        CHECK(story.advance_to_next_text());
        story.draw(27);
        const auto without_last_row = story.frame();
        story.draw(-1);
        CHECK(changed(without_last_row, 225, 678, 320, 713));
        dc4::set_language(previous_language);
    }

    CHECK(scene.variable(99, 249) == 1);
    scene.set_variable(99, 249, 0);
    CHECK(scene.variable(99, 249) == 1);
    dc4::AudioEngine mixer;
    scene.set_audio(&mixer, nullptr);
    CHECK(mixer.play_pcm(8, std::vector<int16_t>(441, 1000), 44100, 1));
    CHECK(scene.variable(99, 249) == 0);
    mixer.set_user_volume(dc4::AudioGroup::Voice, 0);
    CHECK(scene.variable(99, 249) == 1);
    mixer.set_user_volume(dc4::AudioGroup::Voice, 100);
    CHECK(scene.variable(99, 249) == 0);
    std::vector<int16_t> output(882);
    mixer.render_pcm(output.data(), 441);
    CHECK(scene.variable(99, 249) == 1);

    title.bytes[8] = 0x69;
    title.bytes[9] = 0x99;
    write_file(root / "sequel/MES/main.mes", title.bytes);
    CHECK(!dc4::is_dcpc_game((root / "sequel").string()));
}

void dcpc_given_name_regression(const fs::path& root) {
    const auto scenario = root / "MES/first.mes";
    const auto saves = root / "SaveData";
    const auto name_path = saves / "dcpc-name.dat";
    Script chapter;
    chapter.bytes = {1, 0, 0, 0, 0, 0, 0, 0, 0x63, 0x21, 0x03, 0, 0};
    chapter.bytes[4] = uint8_t(chapter.bytes.size() - 8);
    const auto line = [](Script& script, uint8_t opcode, const std::string& text) {
        script.bytes.push_back(opcode);
        for (unsigned char ch : text) script.bytes.push_back(uint8_t(ch ^ 0xFF));
        script.bytes.push_back(0);
    };
    const auto header = chapter;
    line(chapter, 0x4B, "$n");
    line(chapter, 0x4C, "Hi $n, from $n.");
    chapter.bytes.insert(chapter.bytes.end(), {0x07, 0, 0});
    line(chapter, 0x4B, "Nemu");
    line(chapter, 0x4C, "Hi $n!");
    chapter.bytes.push_back(0);
    write_file(scenario, chapter.bytes);

    const std::string default_name = "\x8F\x83\x88\xEA";
    dc4scene::SceneRunner story(root.string());
    CHECK(!story.set_dcpc_given_name("Raka"));
    CHECK(story.load_script(scenario.string()));
    story.load_dcpc_given_name(saves.string());
    CHECK(story.dcpc_given_name() == default_name);
    story.set_latin_mode(true);
    CHECK(story.dcpc_default_given_name() == default_name);
    CHECK(story.dcpc_given_name() == default_name);
    CHECK(story.advance_to_next_text() && story.speaker() == default_name);

    std::vector<uint8_t> system(0x6D4);
    const std::string native_name = "Seiji";
    std::copy(native_name.begin(), native_name.end(), system.begin() + 0x5C);
    write_file(saves / "system.dat", system);

    CHECK(story.load_script(scenario.string()));
    story.load_dcpc_given_name(saves.string());
    CHECK(story.advance_to_next_text() && story.speaker() == native_name);
    CHECK(story.current_line() == "Hi Seiji, from Seiji.");
    std::vector<uint8_t> snapshot, native, later_snapshot;
    CHECK(story.capture_state(&snapshot));
    CHECK(story.capture_pc_save(&native));
    CHECK(story.advance_to_next_text() && story.current_line() == "Hi Seiji!");
    CHECK(story.capture_state(&later_snapshot));

    CHECK(!story.set_dcpc_given_name(""));
    CHECK(!story.set_dcpc_given_name("A$n"));
    CHECK(!story.set_dcpc_given_name("ABCDEFGHIJK"));
    CHECK(!story.set_dcpc_given_name(std::string(1, '\x83')));
    std::string japanese;
    for (int i = 0; i < 10; ++i) japanese += "\x97\xA4";
    CHECK(!story.set_dcpc_given_name(japanese + "\x97\xA4"));
    CHECK(story.set_dcpc_given_name(japanese));
    const std::string custom = "Andi-Johan";
    CHECK(story.set_dcpc_given_name(custom));
    CHECK(fs::is_regular_file(name_path));

    dc4scene::SceneRunner reopened(root.string());
    CHECK(reopened.load_script(scenario.string()));
    reopened.load_dcpc_given_name(saves.string());
    CHECK(reopened.dcpc_given_name() == custom);
    CHECK(reopened.restore_state(snapshot));
    CHECK(reopened.speaker() == custom && reopened.current_line() == "Hi " + custom + ", from " + custom + ".");
    CHECK(reopened.restore_state(later_snapshot));
    CHECK(reopened.speaker() == "Nemu" && reopened.current_line() == "Hi " + custom + "!");
    CHECK(reopened.restore_pc_save(native));
    CHECK(reopened.speaker() == custom && reopened.current_line() == "Hi " + custom + ", from " + custom + ".");
    CHECK(reopened.capture_state(&snapshot));

    reopened.set_latin_mode(true);
    CHECK(reopened.set_dcpc_given_name(reopened.dcpc_default_given_name()));
    CHECK(reopened.dcpc_given_name() == default_name && fs::exists(name_path));
    CHECK(reopened.restore_state(snapshot));
    CHECK(reopened.speaker() == default_name && reopened.current_line() == "Hi " + default_name + ", from " + default_name + ".");
    CHECK(reopened.set_dcpc_given_name(native_name) && !fs::exists(name_path));
    CHECK(reopened.restore_state(snapshot));
    CHECK(reopened.speaker() == native_name && reopened.current_line() == "Hi Seiji, from Seiji.");
    std::ifstream original(saves / "system.dat", std::ios::binary);
    CHECK(std::vector<uint8_t>(std::istreambuf_iterator<char>(original), {}) == system);

    auto translated = header;
    line(translated, 0x4B, "$n");
    line(translated, 0x4C, u8"Olá $n.");
    translated.bytes.push_back(0);
    const auto translated_scenario = root / "MES/translated.mes";
    write_file(translated_scenario, translated.bytes);
    const auto translated_name = dc4scene::sjis_to_utf16(japanese);
    CHECK(reopened.set_dcpc_given_name(japanese));
    dc4::configure_resources(root.string(), "", "utf-8");
    CHECK(reopened.load_script(translated_scenario.string()));
    reopened.load_dcpc_given_name(saves.string());
    CHECK(reopened.advance_to_next_text());
    CHECK(dc4scene::sjis_to_utf16(reopened.speaker()) == translated_name);
    CHECK(reopened.visible_text() == u"Olá " + translated_name + u".");
    fs::remove(name_path);
    write_file(name_path, {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K'});
    reopened.load_dcpc_given_name(saves.string());
    CHECK(reopened.dcpc_given_name() == native_name);
    dc4::configure_resources("", "");
}

void dcpc_replay_progress_regression(const fs::path& root) {
    const auto game = root / "AdvData";
    const auto saves = game / "SaveData";
    const auto profile_path = saves / "system-profile.dat";
    const auto story_path = game / "MES/earned.mes";
    const auto replay_path = game / "MES/replayed.mes";
    const auto next_path = game / "MES/next.mes";
    const auto write_scene = [&](const fs::path& path, const char* background, char line, const char* next) {
        Script script;
        script.bytes = {1, 0, 0, 0, 0, 0, 0, 0, 0x63, 0x21};
        script.string(0x2E, background);
        script.bytes.insert(script.bytes.end(), {0x03, 0, 0});
        script.bytes[4] = uint8_t(script.bytes.size() - 8);
        script.bytes.insert(script.bytes.end(), {0x4C, uint8_t(line ^ 0xFF), 0, 0x07, 0, 0});
        if (next) script.string(0x36, next);
        script.bytes.push_back(0);
        write_file(path, script.bytes);
    };
    write_scene(story_path, "event\\earned", 'A', "next");
    write_scene(replay_path, "event\\replayed", 'R', "next");
    write_scene(next_path, "event\\earned", 'B', nullptr);
    write_image(game / "GRP/EVENT/earned.crx", 64, 36);
    write_image(game / "GRP/EVENT/replayed.crx", 64, 36);

    constexpr size_t cg_start = 784;
    constexpr size_t scene_start = cg_start + 2 * 128 + 4;
    std::vector<uint8_t> names(scene_start + 2 * 188);
    names[0] = 6;
    names[cg_start - 4] = names[scene_start - 4] = 2;
    std::memcpy(names.data() + cg_start, "event\\earned", 12);
    std::memcpy(names.data() + cg_start + 128, "event\\replayed", 14);
    std::memcpy(names.data() + scene_start, "EARNED", 6);
    std::memcpy(names.data() + scene_start + 188, "REPLAYED", 8);
    write_file(game / "DAT/names.dat", names);

    std::vector<uint8_t> bundled(0x6D4);
    bundled[0x2D4 + 200] = 1;
    write_file(game / "system.dat", bundled);

    std::vector<uint8_t> pc(0x6D4);
    pc[0xD4] = pc[0xD4 + 9] = 1;
    pc[0x2D4] = pc[0x2D4 + 722] = 1;
    pc[0x70 + 31] = 1;
    write_file(root / "SYSTEM.DAT", pc);

    std::vector<uint8_t> old_profile(12 + 512);
    std::memcpy(old_profile.data(), "ARISACG", 8);
    old_profile[8] = old_profile[12 + 123] = 1;
    write_file(profile_path, old_profile);

    dc4scene::SceneRunner scene(game.string());
    scene.set_use_system_menu(false);
    CHECK(scene.load_script(story_path.string()));
    CHECK(scene.load_dcpc_gallery_progress(saves.string()));
    CHECK(scene.variable(97, 0) == 0 && scene.variable(97, 9) == 0 && scene.variable(97, 123) == 0);
    CHECK(scene.variable(98, 0) == 0 && scene.variable(98, 200) == 0 && scene.variable(98, 722) == 0);
    CHECK(scene.variable(100, 31) == 0);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
    CHECK(scene.variable(97, 0) == 1 && scene.variable(98, 0) == 0);
    const auto early = saves / "slot1.dc4sav";
    CHECK(scene.save_state(early.string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "B");
    CHECK(scene.variable(98, 0) == 1);

    scene.set_variable(9, 7, 1);
    CHECK(scene.load_script(replay_path.string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "R");
    CHECK(!scene.save_load_allowed() && !scene.save_state((saves / "slot2.dc4sav").string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "B");
    CHECK(scene.variable(97, 1) == 0 && scene.variable(98, 1) == 0);
    scene.finish_replay();
    const auto active = saves / "dcpc01.dat";
    CHECK(scene.save_state(active.string()));
    const fs::path companion = active.string() + ".arisa";
    CHECK(fs::is_regular_file(companion));

    dc4scene::SceneRunner restored(game.string());
    CHECK(restored.load_script(story_path.string()));
    CHECK(restored.load_dcpc_gallery_progress(saves.string()));
    CHECK(restored.variable(97, 0) == 1 && restored.variable(98, 0) == 1);
    CHECK(restored.load_state(early.string()));
    CHECK(restored.variable(97, 0) == 1 && restored.variable(98, 0) == 1);
    CHECK(restored.variable(97, 1) == 0 && restored.variable(98, 722) == 0);

    const auto native_only = root / "native-only";
    fs::create_directories(native_only);
    fs::copy_file(active, native_only / active.filename());
    dc4scene::SceneRunner native(game.string());
    CHECK(native.load_script(story_path.string()));
    CHECK(native.load_dcpc_gallery_progress(native_only.string()));
    CHECK(native.variable(97, 0) == 1 && native.variable(98, 0) == 0);

    const auto archive = saves / ".retired-saves";
    fs::create_directories(archive);
    fs::rename(active, archive / active.filename());
    fs::copy_file(companion, archive / companion.filename());
    fs::rename(early, archive / early.filename());
    CHECK(scene.save_state((saves / ".arisa32-pause-id.dc4save").string()));

    dc4scene::SceneRunner reset(game.string());
    CHECK(reset.load_script(story_path.string()));
    CHECK(reset.load_dcpc_gallery_progress(saves.string()));
    CHECK(reset.variable(97, 0) == 0 && reset.variable(98, 0) == 0);

    scene.set_variable(97, 9, 1);
    scene.set_variable(98, 200, 1);
    scene.set_variable(98, 722, 1);
    scene.set_variable(98, 884, 1);
    scene.set_variable(100, 31, 1);
    std::vector<uint8_t> legacy;
    CHECK(scene.capture_state(&legacy));
    CHECK(legacy.at(8) == 21);
    legacy[8] = 20;
    const auto old_slot = saves / "slot1.dc4sav";
    write_file(old_slot, legacy);

    dc4scene::SceneRunner migrated(game.string());
    CHECK(migrated.load_script(story_path.string()));
    CHECK(migrated.load_dcpc_gallery_progress(saves.string()));
    CHECK(migrated.load_state(old_slot.string()));
    CHECK(migrated.current_line() == "B" && migrated.variable(97, 0) == 1);
    CHECK(migrated.variable(98, 884) == 1);
    CHECK(migrated.variable(97, 9) == 0 && migrated.variable(100, 31) == 0);
    CHECK(migrated.variable(98, 0) == 0 && migrated.variable(98, 200) == 0 && migrated.variable(98, 722) == 0);

    std::ifstream pc_file(root / "SYSTEM.DAT", std::ios::binary);
    const std::vector<uint8_t> unchanged((std::istreambuf_iterator<char>(pc_file)), {});
    CHECK(unchanged == pc);
}

void dcpc_route_clear_regression(const fs::path& root) {
    const auto game = root / "AdvData";
    const auto saves = game / "SaveData";
    const auto checkpoint = game / "MES/checkpoint.mes";
    const auto autosave = saves / "dcpc00.dat";
    const auto old_slot = saves / "slot1.dc4sav";
    const auto make_story = [](const fs::path& file, const std::vector<uint16_t>& clears) {
        Script script;
        script.bytes = {1, 0, 0, 0, 5, 0, 0, 0, 0x63, 0x21, 0x03, 0, 0};
        script.bytes.insert(script.bytes.end(), {0x4C, uint8_t('A' ^ 0xFF), 0, 0x07, 0, 0});
        for (uint16_t clear : clears) script.words(0x58, 100, clear, 1, clear == 58 ? 0 : 1);
        if (!clears.empty()) script.string(0x36, "checkpoint");
        script.bytes.push_back(0);
        write_file(file, script.bytes);
    };
    make_story(checkpoint, {});
    const auto first_routes = game / "MES/first.mes";
    const auto final_route = game / "MES/last.mes";
    const auto dc = game / "MES/all_end.mes";
    make_story(first_routes, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
    make_story(final_route, {12});
    make_story(dc, {58});

    std::vector<uint8_t> bundled(0x6D4);
    std::fill_n(bundled.begin() + 0x70, 13, 1);
    bundled[0x70 + 58] = 1;
    write_file(game / "system.dat", bundled);
    const auto check_routes = [](const dc4scene::SceneRunner& scene, int count) {
        for (uint16_t index = 0; index < 13; ++index)
            CHECK((scene.variable(100, index) != 0) == (index < count));
    };
    const auto play_ending = [](dc4scene::SceneRunner& scene, const fs::path& file) {
        CHECK(scene.load_script(file.string()));
        CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
        CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
        CHECK(scene.script_name() == "checkpoint.mes");
    };
    const auto read_record = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::vector<uint8_t>(std::istreambuf_iterator<char>(input), {});
    };

    dc4scene::SceneRunner scene(game.string());
    scene.set_auto_save_path(autosave.string());
    CHECK(scene.load_script(checkpoint.string()));
    CHECK(scene.load_dcpc_gallery_progress(saves.string()));
    check_routes(scene, 0);
    CHECK(scene.variable(100, 58) == 0);
    CHECK(scene.advance_to_next_text());
    CHECK(scene.save_state(old_slot.string()));
    CHECK(scene.save_state(autosave.string()));
    const auto native = read_record(autosave);
    CHECK(native.size() == 8004);
    play_ending(scene, first_routes);
    play_ending(scene, first_routes);
    check_routes(scene, 12);
    CHECK(scene.variable(100, 0) == 2);
    scene.set_variable(9, 7, 1);
    play_ending(scene, final_route);
    check_routes(scene, 12);
    scene.finish_replay();

    dc4scene::SceneRunner restarted(game.string());
    restarted.set_auto_save_path(autosave.string());
    CHECK(restarted.load_script(checkpoint.string()));
    CHECK(restarted.load_dcpc_gallery_progress(saves.string()));
    check_routes(restarted, 12);
    CHECK(restarted.variable(100, 0) == 2);
    CHECK(restarted.load_state(old_slot.string()));
    check_routes(restarted, 12);
    play_ending(restarted, final_route);
    check_routes(restarted, 13);
    CHECK(restarted.variable(100, 58) == 0);
    play_ending(restarted, dc);
    CHECK(restarted.variable(100, 58) == 1);
    CHECK(read_record(autosave) == native);

    dc4scene::SceneRunner resumed(game.string());
    CHECK(resumed.load_state(autosave.string()) && resumed.current_line() == "A");
    check_routes(resumed, 13);
    CHECK(resumed.variable(100, 58) == 1);

    fs::rename(autosave, root / autosave.filename());
    dc4scene::SceneRunner reset(game.string());
    CHECK(reset.load_script(checkpoint.string()));
    CHECK(reset.load_dcpc_gallery_progress(saves.string()));
    check_routes(reset, 0);
    CHECK(reset.variable(100, 58) == 0);

    const auto native_only = saves / "dcpc01.dat";
    write_file(native_only, native);
    reset.set_auto_save_path(autosave.string());
    CHECK(reset.load_state(native_only.string()));
    play_ending(reset, final_route);
    CHECK(read_record(native_only) == native);
    CHECK(!fs::exists(autosave));
    dc4scene::SceneRunner imported(game.string());
    CHECK(imported.load_script(checkpoint.string()));
    CHECK(imported.load_dcpc_gallery_progress(saves.string()));
    CHECK(imported.variable(100, 12) == 1);
    CHECK(imported.load_state(native_only.string()) && imported.current_line() == "A");
}

void dcpc_replay_page_regression(const fs::path& root) {
    write_image(root / "GRP/system/numbers.crx", 32, 32);
    Script menu;
    menu.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    menu.string(0x2F, "system\\numbers");
    menu.words(0x53, 30, 40, 0, 0);
    menu.words(0x52, 32, 32, 1, 1);
    menu.bytes.insert(menu.bytes.end(), {0x4C, uint8_t('1' ^ 0xFF), 0});
    menu.bytes.insert(menu.bytes.end(), {0x17, 0, 0, 0x22, 0, 0});
    menu.words(0x53, 35, 40, 0, 0);
    menu.words(0x52, 32, 32, 1, 1);
    menu.bytes.insert(menu.bytes.end(), {0x4C, uint8_t('2' ^ 0xFF), 0, 0});
    const auto path = root / "MES/mem_test.mes";
    write_file(path, menu.bytes);

    dc4scene::SceneRunner scene(root.string());
    scene.set_animation_enabled(false);
    CHECK(scene.load_ui_script(path.string()));
    CHECK(scene.load_script(path.string()));
    const auto red_at = [&](int x, int y) { return scene.frame()[(y * dc4scene::kScreenW + x) * 4]; };
    CHECK(scene.advance_to_next_text() && scene.current_line() == "1");
    scene.draw(-1);
    CHECK(red_at(197, 50) == 240);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "2");
    scene.draw(-1);
    CHECK(red_at(197, 50) == 0);
    CHECK(red_at(203, 50) == 240);
}

void dc1_fandisk_replay_page_regression(const fs::path& root) {
    for (uint16_t version : {dc4::kDcwsMesVersion, dc4::kDcsvMesVersion, dc4::kDcasMesVersion}) {
        const auto data = root / std::to_string(version);
        write_image(data / "GRP/system/numbers.crx", 32, 32);
        const bool dcas = version == dc4::kDcasMesVersion;
        Script menu;
        menu.bytes = {1, 0, 0, 0, 2, 0, 0, 0, uint8_t(version), uint8_t(version >> 8)};
        menu.string(dcas ? 0x31 : 0x34, "system/numbers");
        const auto chip = [&](int x, int y) {
            menu.words(dcas ? 0x53 : 0x56, x, y, 0, 0);
            menu.words(dcas ? 0x52 : 0x55, 32, 32, 6, 1);
        };
        const auto pause = [&](char value) {
            menu.bytes.insert(menu.bytes.end(), {0x0D, 1, 0});
            menu.bytes.insert(menu.bytes.end(), {uint8_t(dcas ? 0x4C : 0x4F),
                uint8_t(value - 0x20), 0, 0x07, 0, 0});
        };
        chip(30, 40);
        chip(30, 80);
        pause('1');
        menu.bytes.insert(menu.bytes.end(), {0x17, 0, 0, 0x21, 0, 0});
        chip(100, 40);
        pause('2');
        menu.bytes.insert(menu.bytes.end(), {0, 0, 0});
        const auto path = data / "MES/mem_test.mes";
        write_file(path, menu.bytes);
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(false);
        CHECK(scene.load_ui_script(path.string()));
        CHECK(scene.load_script(path.string()));
        CHECK(scene.advance_to_next_text() && scene.current_line() == "1");
        scene.draw(-1);
        const auto red_at = [&](int x, int y) {
            return scene.frame()[(y * dc4scene::kScreenW + x) * 4];
        };
        CHECK(red_at(197, 50) == 240 && red_at(197, 100) == 240);
        CHECK(scene.advance_to_next_text() && scene.current_line() == "2");
        scene.draw(-1);
        CHECK(red_at(197, 50) == 0 && red_at(197, 100) == 0);
        CHECK(red_at(282, 50) == 240);
    }
}

void dcpc_native_choice_regression(const fs::path& root) {
    Script code;
    code.bytes = {0x63, 0x21, 0x1D, 1, 0, 0x03, 1, 0};
    const auto text = [&](uint8_t op, std::string value) {
        for (char& ch : value) ch = char(static_cast<unsigned char>(ch) ^ 0xFF);
        code.string(op, value);
    };
    const size_t dialogue = code.bytes.size();
    text(0x4B, "Nemu");
    text(0x4C, "Which way?");
    code.bytes.insert(code.bytes.end(), {0x07, 0, 0, 0x03, 2, 0});
    const size_t choice_setup = code.bytes.size();
    code.bytes.insert(code.bytes.end(), {0x04, 3, 0});
    const size_t choice = code.bytes.size();
    code.bytes.insert(code.bytes.end(), {0x08, 1, 0});
    code.string(0x45, "continue");
    text(0x4D, "Go ahead");
    code.bytes.insert(code.bytes.end(), {0x09, 24, 0});
    code.string(0x32, "continue");
    text(0x4C, "CONTINUED");
    code.bytes.push_back(0);

    Script mes;
    mes.bytes = {4, 0, 0, 0};
    for (size_t offset : {size_t(2), dialogue, choice_setup, choice}) {
        mes.word(uint16_t(offset));
        mes.word(0);
    }
    mes.bytes.insert(mes.bytes.end(), code.bytes.begin(), code.bytes.end());
    const auto scenario = root / "MES/0223a_f02.mes";
    write_file(scenario, mes.bytes);

    dc4scene::SceneRunner scene(root.string());
    CHECK(scene.load_script(scenario.string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "Which way?");
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_choice());
    const auto slot = root / "SaveData/dcpc02.dat";
    CHECK(scene.save_state(slot.string(), 8));
    CHECK(fs::is_regular_file(slot.string() + ".arisa"));
    const auto metadata = dc4scene::read_dcpc_save_metadata(slot.string());
    CHECK(metadata.story_date == u"２月２３日（土）");
    CHECK(!metadata.timestamp.empty());

    const auto pc_only = root / "pc-only/dcpc02.dat";
    fs::create_directories(pc_only.parent_path());
    fs::copy_file(slot, pc_only, fs::copy_options::overwrite_existing);
    dc4scene::SceneRunner restored(root.string());
    CHECK(restored.load_script(scenario.string()));
    CHECK(restored.load_state(pc_only.string()));
    CHECK(restored.waiting_for_choice() && restored.choices().size() == 1);
    CHECK(restored.current_line() == "Which way?" && restored.speaker() == "Nemu");
    CHECK(restored.script_position() == scene.script_position());
}

void dcpc_map_save_regression(const fs::path& root) {
    Script code;
    code.bytes = {0x63, 0x21};
    code.string(0x2F, "system/mapchip");
    code.string(0x32, "menu0");
    code.bytes.insert(code.bytes.end(), {0x04, 0, 0});
    const size_t checkpoint = code.bytes.size();
    code.bytes.insert(code.bytes.end(), {0x1B, 1, 0});
    code.string(0x3B, "menu0");
    code.bytes.insert(code.bytes.end(), {0x04, 1, 0});
    const size_t layout = code.bytes.size();
    code.bytes.insert(code.bytes.end(), {0x17, 0, 0});
    code.words(0x4F, 40, 88, 192, 120);
    code.string(0x3B, "pos0");
    code.words(0x50, 40, 88, 40, 88);
    code.words(0x52, 32, 24, 1, 99);
    code.string(0x3C, "opt");
    code.bytes.insert(code.bytes.end(), {0x0A, 0, 0});
    code.string(0x32, "pos0");
    code.words(0x58, 8, 1, 7, 0);
    code.bytes.push_back(0);
    Script mes;
    mes.bytes = {2, 0, 0, 0};
    for (size_t offset : {checkpoint, layout}) { mes.word(uint16_t(offset)); mes.word(0); }
    mes.bytes.insert(mes.bytes.end(), code.bytes.begin(), code.bytes.end());
    const auto scenario = root / "MES/map0225b.mes";
    write_image(root / "GRP/system/mapchip.crx", 32, 24);
    write_file(scenario, mes.bytes);
    write_file(root / "MES/main.mes", mes.bytes);
    dc4scene::SceneRunner scene(root.string());
    CHECK(scene.load_script(scenario.string()));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.draw(-1);
    const auto slot = root / "SaveData/dcpc02.dat";
    CHECK(scene.save_state(slot.string(), 3));
    if (!fs::exists(slot)) return;
    const auto native = root / "pc-only.dat";
    fs::copy_file(slot, native, fs::copy_options::overwrite_existing);
    for (const auto& path : {slot, native}) {
        dc4scene::SceneRunner restored(root.string());
        CHECK(restored.load_state(path.string()));
        restored.update(60000); restored.finish_script_wait();
        CHECK(restored.waiting_for_time() && !restored.advance_to_next_text());
        CHECK(restored.script_position() == scene.script_position());
        CHECK(restored.variable(9, 20) == 3 && restored.variable(8, 1) == 0);
        restored.draw(-1);
        CHECK(restored.frame() == scene.frame());
        const auto target = restored.hit_test(250, 120);
        CHECK(target && *target == "pos0" && restored.jump_to_label(*target));
        restored.advance_to_next_text();
        CHECK(restored.variable(8, 1) == 7);
    }
    CHECK(scene.load_script((root / "MES/main.mes").string()));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    CHECK(!scene.save_state((root / "menu.dat").string()));
}

void dcpc_dialogue_history_regression(const fs::path& root) {
    const auto previous_language = dc4::get_language();
    dc4::set_language(dc4::Language::Indonesian);
    Script code;
    code.bytes = {0x63, 0x21};
    std::vector<size_t> labels{2};
    const std::string pause = "\x81\x45 \x81\x45 \x81\x45";
    const std::string second = "Two\xA5" "words$here";
    const std::array<std::string, 7> lines{"First", " \x81\x40", "@cr\\n@t10",
                                           pause, second, "Latest", "Next"};
    const std::array<std::u16string, 6> visible_lines{u"First", u"  ", u"\n",
        u"\u30fb \u30fb \u30fb", u"Two words here", u"Latest"};
#ifdef ARISA32_TEST_CP932
    CHECK(dc4scene::sjis_to_utf16(pause) == u"     ");
#else
    CHECK(dc4scene::sjis_to_utf16(pause) == u"\u3045 \u3045 \u3045");
#endif
    const auto text = [&](uint8_t op, std::string value) {
        for (char& ch : value) ch = char(static_cast<unsigned char>(ch) ^ 0xFF);
        code.string(op, value);
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        code.bytes.push_back(0x03);
        code.word(uint16_t(i + 1));
        labels.push_back(code.bytes.size());
        text(0x4B, i == 0 ? "Sakura" : "Nemu");
        text(0x4C, lines[i]);
        code.bytes.insert(code.bytes.end(), {0x07, 0, 0});
    }
    code.bytes.push_back(0);

    Script mes;
    mes.bytes.clear();
    mes.word(uint16_t(labels.size()));
    mes.word(0);
    for (size_t offset : labels) {
        mes.word(uint16_t(offset));
        mes.word(0);
    }
    mes.bytes.insert(mes.bytes.end(), code.bytes.begin(), code.bytes.end());
    const auto scenario = root / "MES/0223a_f02.mes";
    write_file(scenario, mes.bytes);

    Script ui;
    ui.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    ui.words(0x4F, 704, 504, 792, 528);
    ui.string(0x3B, ":up");
    ui.words(0x4F, 704, 536, 792, 560);
    ui.string(0x3B, ":down");
    ui.bytes.push_back(0);
    const auto start_script = root / "MES/start.mes";
    write_file(start_script, ui.bytes);

    const auto verify_navigation = [&](dc4scene::SceneRunner& scene) {
        const auto* up = scene.hit_test(1058, 619);
        const auto* down = scene.hit_test(1058, 657);
        CHECK(up && *up == ":up");
        CHECK(down && *down == ":down");

        const auto live_pc = scene.script_position();
        CHECK(scene.current_line() == "Latest");
        CHECK(!scene.browse_dialogue(1));
        CHECK(scene.browse_dialogue(-1) && scene.displayed_line() == second);
        CHECK(scene.browse_dialogue(-1) && scene.displayed_line() == pause);
        CHECK(scene.browse_dialogue(-1) && scene.displayed_line() == "First");
        CHECK(scene.displayed_speaker() == "Sakura");
        CHECK(!scene.browse_dialogue(-1) && scene.displayed_line() == "First");
        CHECK(!scene.advance_to_next_text());
        CHECK(scene.browse_dialogue(1) && scene.displayed_line() == pause);
        CHECK(scene.browse_dialogue(1) && scene.displayed_line() == second);
        CHECK(scene.browse_dialogue(1) && scene.displayed_line() == "Latest");
        CHECK(!scene.reviewing_dialogue() && scene.displayed_speaker() == "Nemu");
        for (int tap = 0; tap < 3; ++tap) {
            CHECK(!scene.browse_dialogue(1) && scene.displayed_line() == "Latest");
        }
        CHECK(scene.browse_dialogue(-1));
        scene.return_to_dialogue();
        CHECK(scene.displayed_line() == "Latest" && scene.script_position() == live_pc);
        CHECK(scene.advance_to_next_text() && scene.current_line() == "Next");
    };

    dc4scene::SceneRunner scene(root.string());
    CHECK(scene.load_ui_script(start_script.string()));
    CHECK(scene.load_script(scenario.string()));
    CHECK(!scene.hit_test(1058, 619) && !scene.hit_test(1058, 657));
    for (size_t i = 0; i < visible_lines.size(); ++i) {
        CHECK(scene.advance_to_next_text() && scene.current_line() == lines[i]);
        CHECK(scene.visible_text() == visible_lines[i]);
    }
    const int pc_volume = scene.variable(99, 7);
    const int snapshot_volume = 17;
    scene.set_variable(99, 7, snapshot_volume);
    const auto slot = root / "SaveData/dcpc02.dat";
    CHECK(scene.save_state(slot.string()));
    CHECK(fs::is_regular_file(slot.string() + ".arisa"));
    const auto pc_only = root / "pc-only/dcpc02.dat";
    fs::create_directories(pc_only.parent_path());
    fs::copy_file(slot, pc_only, fs::copy_options::overwrite_existing);

    verify_navigation(scene);
    const auto verify_restore = [&](const fs::path& save, int expected_volume) {
        dc4scene::SceneRunner restored(root.string());
        CHECK(restored.load_ui_script(start_script.string()));
        CHECK(restored.load_script(scenario.string()));
        if (!restored.load_state(save.string())) throw std::runtime_error(restored.last_error());
        CHECK(restored.variable(99, 7) == expected_volume);
        verify_navigation(restored);
    };
    verify_restore(slot, snapshot_volume);
    verify_restore(pc_only, pc_volume);
    dc4::set_language(previous_language);
}

void dcpc_title_transition_regression(const fs::path& root) {
    auto mes = [] {
        Script script;
        script.bytes = {1,0,0,0,2,0,0,0,0x63,0x21};
        return script;
    };
    Script story = mes();
    story.string(0x2e, "bg\\story");
    story.bytes.insert(story.bytes.end(), {0x0d, 5, 0, 0x4c, uint8_t('S' ^ 0xff), 0, 0});
    write_file(root / "MES/story.mes", story.bytes);
    write_image(root / "GRP/BG/story.CRX", 800, 600);

    Script menu = mes();
    menu.string(0x32, "title1");
    menu.bytes.insert(menu.bytes.end(), {0x0d, 14, 4});
    menu.string(0x36, "main");
    menu.bytes.push_back(0);
    write_file(root / "MES/advmenu.mes", menu.bytes);
    write_image(root / "GRP/SYSTEM/eff.CRX", 800, 32);

    Script title = mes();
    title.string(0x2e, "system\\titlesc");
    title.bytes.insert(title.bytes.end(), {0x0d, 5, 0, 0x12, 5, 0});
    title.words(0x5e, 0, uint16_t(-600), 0, 2);
    title.string(0x32, "menu0");
    title.bytes.insert(title.bytes.end(), {0x4c, uint8_t('T' ^ 0xff), 0});
    title.string(0x32, "start");
    title.bytes.insert(title.bytes.end(), {0x0d, 14, 6, 0x0d, 2, 0});
    title.string(0x36, "story");
    title.bytes.push_back(0);
    write_file(root / "MES/main.mes", title.bytes);
    write_image(root / "GRP/SYSTEM/titlesc.CRX", 800, 1200);

    dc4scene::SceneRunner scene(root.string());
    scene.set_use_system_menu(false);
    scene.set_animation_enabled(true);
    CHECK(scene.load_script((root / "MES/story.mes").string()));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "S");
    const auto lit_pixels = [](const auto& frame) {
        size_t lit = 0;
        for (size_t i = 0; i < frame.size(); i += 4) {
            lit += frame[i] != 0 || frame[i + 1] != 0 || frame[i + 2] != 0;
        }
        return lit;
    };
    scene.draw(-1);
    const size_t full = lit_pixels(scene.frame());
    CHECK(full == 960 * 720);
    CHECK(scene.return_to_dcpc_title());
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    CHECK(dc4::save_lower(scene.script_name()) == "advmenu.mes");
    scene.update(400);
    scene.draw(-1);
    const size_t returning = lit_pixels(scene.frame());
    CHECK(returning > 0 && returning < full);
    scene.update(4000);
    CHECK(scene.script_ready());
    scene.draw(-1);
    CHECK(lit_pixels(scene.frame()) == 0);
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    CHECK(dc4::save_lower(scene.script_name()) == "main.mes");

    auto blue = [&](int y) {
        scene.draw(-1);
        return scene.frame()[(size_t(y) * dc4scene::kScreenW + 400) * 4 + 2];
    };
    CHECK(blue(540) == 40);
    scene.update(1000);
    CHECK(scene.script_ready());
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(900);
    CHECK(scene.waiting_for_time());
    CHECK(blue(540) > 40 && blue(60) == 40);
    scene.finish_script_wait();
    CHECK(!scene.waiting_for_time());
    CHECK(blue(60) == 240);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "T");

    scene.draw(-1);
    const auto title_frame = scene.frame();
    CHECK(scene.jump_to_label("start"));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(400);
    scene.draw(-1);
    const size_t starting = lit_pixels(scene.frame());
    CHECK(starting > 0 && starting < full);
    CHECK(starting != returning);
    scene.update(4000);
    scene.draw(-1);
    CHECK(scene.script_ready() && lit_pixels(scene.frame()) == 0);
    scene.advance_to_next_text();
    scene.finish_script_wait();
    CHECK(scene.advance_to_next_text() && scene.current_line() == "S");
    scene.draw(-1);
    const auto story_frame = scene.frame();

    for (const auto effect : {dc4scene::DcpcMenuExit::TitleLoad, dc4scene::DcpcMenuExit::SlotLoad,
                              dc4scene::DcpcMenuExit::QuickLoad}) {
        CHECK(scene.start_dcpc_menu_exit(title_frame, effect));
        dc4ui::Dc2pcMenuTransition presentation;
        presentation.start_custom_outgoing(title_frame, 0, 0,
            [&](uint32_t ms) { return scene.update_classic_menu_exit(ms); },
            [&](std::vector<uint8_t>* frame) { scene.draw_classic_menu_exit(frame); });
        std::vector<uint8_t> frame;
        CHECK(!presentation.update(160));
        CHECK(presentation.draw(&frame));
        const size_t lit = lit_pixels(frame);
        if (effect == dc4scene::DcpcMenuExit::TitleLoad) {
            CHECK(lit == full && frame != title_frame);
        } else {
            CHECK(lit > 0 && lit < full);
        }
        CHECK(presentation.update(4000));
        CHECK(presentation.draw(&frame) && lit_pixels(frame) == 0);
        presentation.finish();
        scene.draw(-1);
        CHECK(scene.frame() == story_frame);
        CHECK(!scene.waiting_for_time() && scene.current_line() == "S");
    }
}

void dcpc_petal_regression(const fs::path& root) {
    write_image(root / "GRP/BG/story.crx", 800, 600);
    write_image(root / "GRP/SYSTEM/sacra01.crx", 256, 168);
    write_image(root / "GRP/SYSTEM/sacra02.crx", 256, 168);
    Script story;
    story.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    story.string(0x2E, "bg\\story");
    story.bytes.insert(story.bytes.end(), {0x2B, 1, 5, 0x4C, uint8_t('D' ^ 0xFF), 0});
    story.bytes.insert(story.bytes.end(), {0x2B, 4, 5, 0x4C, uint8_t('N' ^ 0xFF), 0});
    story.bytes.insert(story.bytes.end(), {0x2B, 0, 0, 0x4C, uint8_t('C' ^ 0xFF), 0, 0});
    const auto path = root / "MES/story.mes";
    write_file(path, story.bytes);

    dc4scene::SceneRunner scene(root.string());
    scene.set_animation_enabled(true);
    scene.set_visual_effects_enabled(false);
    CHECK(scene.load_script(path.string()));
    for (const auto* line : {"D", "N"}) {
        CHECK(scene.advance_to_next_text() && scene.current_line() == line);
        scene.draw(-1);
        const auto without_petals = scene.frame();
        scene.update(3600);
        scene.draw(-1);
        CHECK(scene.frame() == without_petals);

        scene.set_visual_effects_enabled(true);
        scene.update(3600);
        scene.draw(-1);
        CHECK(scene.frame() != without_petals);
        const auto with_petals = scene.frame();
        scene.update(40);
        scene.draw(-1);
        CHECK(scene.frame() != with_petals);

        scene.set_visual_effects_enabled(false);
        scene.draw(-1);
        CHECK(scene.frame() == without_petals);
    }

    std::vector<uint8_t> snapshot;
    CHECK(scene.capture_state(&snapshot));
    dc4scene::SceneRunner restored(root.string());
    restored.set_animation_enabled(true);
    restored.set_visual_effects_enabled(false);
    CHECK(restored.restore_state(snapshot) && restored.current_line() == "N");
    restored.draw(-1);
    const auto restored_background = restored.frame();
    restored.set_visual_effects_enabled(true);
    restored.update(3600);
    restored.draw(-1);
    CHECK(restored.frame() != restored_background);

    CHECK(restored.advance_to_next_text() && restored.current_line() == "C");
    restored.draw(-1);
    CHECK(restored.frame() == restored_background);
}

void dcpc_config_panel_regression(const fs::path& root) {
    write_image(root / "GRP/SYSTEM/charsel.crx", 24, 32);
    write_image(root / "GRP/SYSTEM/config.crx", 12, 12);
    write_image(root / "GRP/SYSTEM/conchip.crx", 32, 32);
    write_image(root / "GRP/SYSTEM/advchip.crx", 80, 80);
    Script sidebar;
    sidebar.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    sidebar.words(0x53, 496, 0, 0, 0);
    sidebar.words(0x52, 80, 80, 1, 1);
    sidebar.words(0x4F, 496, 0, 576, 80);
    sidebar.string(0x3B, "config");
    sidebar.bytes.push_back(0);
    write_file(root / "MES/advmenu.mes", sidebar.bytes);

    Script option;
    option.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    option.string(0x32, "menu2");
    option.string(0x2E, "system\\config");
    option.string(0x2F, "system\\conchip");
    option.string(0x30, "system\\charsel");
    option.words(0x4F, 32, 32, 64, 64);
    option.string(0x3B, "sysvoice");
    option.words(0x50, 32, 32, 32, 32);
    option.words(0x52, 24, 8, 1, 99);
    option.words(0x4F, 400, 64, 520, 96);
    option.string(0x3B, "menu2");
    option.words(0x50, 410, 500, 31, 99);
    option.words(0x52, 7, 0, 0, 5);
    option.words(0x50, 410, 80, 410, 80);
    option.words(0x52, 24, 4, 1, 2);
    option.words(0x50, 410, 76, 410, 76);
    option.words(0x52, 8, 16, 1, 6);
    // 4-step slider (like Screen Fade Speed, var 99[12]) without kind=7 stops must keep its kind=2 bar.
    option.words(0x4F, 400, 120, 520, 152);
    option.string(0x3B, "menu2");
    option.words(0x50, 410, 500, 4, 99);
    option.words(0x52, 12, 0, 0, 5);
    option.words(0x50, 410, 136, 410, 136);
    option.words(0x52, 24, 4, 1, 2);
    option.words(0x50, 410, 132, 410, 132);
    option.words(0x52, 8, 16, 1, 6);
    option.bytes.insert(option.bytes.end(), {0x0A, 0, 0});
    option.string(0x32, "sysvoice");
    option.words(0x53, 136, 136, 0, 8);
    option.words(0x52, 24, 32, 2, 1);
    option.bytes.insert(option.bytes.end(), {0x17, 0, 0});
    option.words(0x4F, 136, 136, 160, 160);
    option.string(0x3B, "return");
    option.string(0x3C, "return");
    option.bytes.insert(option.bytes.end(), {0x0A, 0, 0});
    option.string(0x32, "return");
    option.string(0x3B, "menu2");
    option.string(0x32, "adv_return");
    option.string(0x37, "advmenu");
    option.bytes.push_back(0);
    const auto path = root / "MES/option.mes";
    write_file(path, option.bytes);

    dc4scene::SceneRunner scene(root.string());
    CHECK(scene.load_ui_script(path.string()));
    CHECK(scene.load_script(path.string()));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    CHECK(scene.handle_slider_touch(0, 663, 96));
    CHECK(scene.handle_slider_touch(1, 663, 96));
    CHECK(scene.variable(99, 7) == 3);
    CHECK(scene.handle_slider_touch(0, 688, 160));
    CHECK(scene.handle_slider_touch(1, 688, 160));
    CHECK(scene.variable(99, 12) == 1);

    const auto green = [](int x, int y) { return (y * dc4scene::kScreenW + x) * 4 + 1; };
    scene.draw(-1);
    const auto config = scene.frame();
    CHECK(config[green(208, 42)] == 50);
    CHECK(config[green(666, 94)] == 50);
    CHECK(config[green(666, 164)] == 50);

    CHECK(scene.jump_to_label("sysvoice"));
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    CHECK(!scene.hit_test(208, 48));
    CHECK(!scene.handle_slider_touch(0, 693, 96));
    const auto* choice = scene.hit_test(330, 170);
    CHECK(choice && *choice == "return");

    scene.draw(-1);
    CHECK(scene.frame()[green(330, 170)] == 50);
    CHECK(scene.frame()[green(208, 42)] == config[green(208, 42)]);
    CHECK(scene.frame()[green(666, 94)] == config[green(666, 94)]);
    CHECK(scene.handle_dc2pc_back());
    scene.advance_to_next_text();
    CHECK(scene.last_error().empty());
    scene.draw(-1);
    CHECK(scene.frame() == config);

    write_image(root / "GRP/BG/story.crx", 800, 600);
    write_image(root / "GRP/BST/character.crx", 64, 96);
    write_image(root / "GRP/SYSTEM/messwin.crx", 760, 384);
    Script story;
    story.bytes = {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21};
    story.bytes.insert(story.bytes.end(), {0x25, 0, 0});
    story.string(0x46, "system\\messwin");
    story.string(0x2E, "bg\\story");
    story.bytes.insert(story.bytes.end(), {0x4C, uint8_t('A' ^ 0xFF), 0});
    story.words(0x60, 230, 120, 0, 0);
    story.string(0x33, "bst\\character");
    story.bytes.insert(story.bytes.end(), {0x4C, uint8_t('B' ^ 0xFF), 0, 0});
    const auto story_path = root / "MES/story.mes";
    write_file(story_path, story.bytes);

    scene.set_animation_enabled(true);
    CHECK(scene.show_message_window("SYSTEM/messwin.crx"));
    CHECK(scene.load_script(story_path.string()));
    scene.set_window_opacity(100);
    scene.set_variable(9, 0, 2);
    scene.set_variable(9, 1, 23);
    scene.set_variable(9, 2, 6);
    const auto red = [](int x, int y) { return (y * dc4scene::kScreenW + x) * 4; };
    const auto character = red(496, 192);
    const auto message = red(300, 500) + 2;
    const auto date = red(232, 22);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
    scene.set_message_visible(false);
    scene.draw(-1);
    const auto background = scene.frame();
    scene.set_message_visible(true);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "B" && scene.sprite(0).visible);
    scene.draw(-1);
    const auto full = scene.frame();
    CHECK(full[character] != background[character]);
    CHECK(full[message] != background[message]);

    CHECK(scene.set_sidebar_visible(true));
    scene.draw(-1);
    const auto open_sidebar = scene.frame();
    CHECK(open_sidebar[character] == 3 * background[character] / 4);
    CHECK(open_sidebar[message] == 3 * background[message] / 4);
    CHECK(open_sidebar[date] < background[date] && open_sidebar[date] > 40);
    CHECK(open_sidebar[green(780, 24)] == 50);
    scene.update(320);
    scene.draw(-1);
    CHECK(scene.frame() == open_sidebar);
    scene.set_variable(99, 10, 0);
    scene.draw(-1);
    CHECK(scene.frame()[character] == background[character] && scene.frame()[message] == background[message]);
    scene.set_variable(99, 10, 1);

    const auto position = scene.script_position();
    CHECK(scene.set_sidebar_visible(false));
    scene.draw(-1);
    CHECK(scene.animating());
    for (const auto pixel : {character, message})
        CHECK(scene.frame()[pixel] == (5 * open_sidebar[pixel] + 3 * full[pixel]) / 8);
    scene.update(320);
    scene.draw(-1);
    CHECK(scene.frame() == full && !scene.animating());
    CHECK(scene.current_line() == "B" && scene.script_position() == position);

    scene.set_visual_effects_enabled(false);
    CHECK(scene.set_sidebar_visible(true));
    CHECK(scene.set_sidebar_visible(false));
    scene.draw(-1);
    CHECK(scene.frame() == full && !scene.animating());
    scene.set_visual_effects_enabled(true);

    CHECK(scene.open_dcpc_config());
    CHECK(!scene.sprite(0).visible);
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.draw(-1);
    CHECK(scene.frame()[character] == 0);
    CHECK(scene.jump_to_label("adv_return"));
    CHECK(scene.advance_to_next_text() && !scene.dcpc_config_active());
    CHECK(scene.sprite(0).visible && scene.current_line() == "B" && scene.script_position() == position);
    scene.draw(-1);
    CHECK(scene.frame() == full);
}

bool dc1_has_config_control(const dc4scene::SceneRunner& scene, const std::string& target) {
    for (int y = 0; y < dc4scene::kScreenH; y += 8) {
        for (int x = 160; x < 1120; x += 8) {
            const auto* hit = scene.hit_test(x, y);
            if (hit && *hit == target) return true;
        }
    }
    return false;
}

bool dc1_activate_config_control(dc4scene::SceneRunner& scene, const std::string& target) {
    if (!dc1_has_config_control(scene, target) || !scene.jump_to_label(target)) return false;
    scene.advance_to_next_text();
    return scene.last_error().empty();
}

bool dc1_same_outside_popup(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after,
                           int popup_y) {
    if (before.size() != after.size()) return false;
    const int left = 520, right = 846;
    const int top = int(std::lround(popup_y * 1.2));
    const int bottom = int(std::lround((popup_y + 128) * 1.2));
    for (int y = 0; y < dc4scene::kScreenH; ++y) {
        for (int x = 0; x < dc4scene::kScreenW; ++x) {
            if (x >= left && x < right && y >= top && y < bottom) continue;
            const size_t at = (size_t(y) * dc4scene::kScreenW + x) * 4;
            if (!std::equal(before.begin() + at, before.begin() + at + 4, after.begin() + at)) return false;
        }
    }
    return true;
}

void dc1_check_config_confirmation(dc4scene::SceneRunner& scene, int synopsis_default,
                                   int popup_y) {
    CHECK(dc1_has_config_control(scene, "init"));
    scene.set_variable(99, 7, 3);
    scene.set_variable(99, 17, 1 - synopsis_default);
    scene.set_variable(100, 0, 2);
    scene.set_variable(97, 5, 1);
    scene.set_variable(98, 5, 1);
    CHECK(scene.jump_to_label("menu2"));
    scene.advance_to_next_text();
    scene.set_pointer(-1, -1, false);
    scene.draw(-1);
    const auto settings_frame = scene.frame();

    CHECK(dc1_activate_config_control(scene, "init"));
    CHECK(scene.waiting_for_time());
    CHECK(dc1_has_config_control(scene, "init1"));
    CHECK(dc1_has_config_control(scene, "menu2"));
    CHECK(!dc1_has_config_control(scene, "init"));
    CHECK(scene.variable(99, 7) == 3);
    CHECK(scene.variable(99, 17) == 1 - synopsis_default);
    scene.draw(-1);
    CHECK(scene.frame() != settings_frame);
    CHECK(dc1_same_outside_popup(settings_frame, scene.frame(), popup_y));
    const int button_x = int(std::lround(500 * 1.2)) + 160;
    const int yes_y = int(std::lround((popup_y + 64) * 1.2));
    const int no_y = int(std::lround((popup_y + 104) * 1.2));
    const auto* yes = scene.hit_test(button_x, yes_y);
    const auto* no = scene.hit_test(button_x, no_y);
    CHECK(yes && *yes == "init1");
    CHECK(no && *no == "menu2");
    CHECK(!scene.hit_test(544, int(std::lround((popup_y + 104) * 1.2))));
    const auto normal = scene.frame();
    scene.set_pointer(button_x, yes_y, false);
    scene.draw(-1);
    const auto hover = scene.frame();
    CHECK(hover != normal);
    scene.set_pointer(button_x, yes_y, true);
    scene.draw(-1);
    CHECK(scene.frame() != hover && scene.frame() != normal);
    scene.set_pointer(-1, -1, false);
    scene.draw(-1);
    CHECK(scene.frame() == normal);
    if (!dc1_has_config_control(scene, "init1")) return;

    CHECK(dc1_activate_config_control(scene, "menu2"));
    CHECK(dc1_has_config_control(scene, "init"));
    CHECK(scene.variable(99, 7) == 3);
    CHECK(scene.variable(99, 17) == 1 - synopsis_default);
    scene.draw(-1);
    CHECK(scene.frame() == settings_frame);

    CHECK(dc1_activate_config_control(scene, "init"));
    CHECK(scene.handle_dc2pc_back());
    scene.advance_to_next_text();
    CHECK(dc1_has_config_control(scene, "init"));
    CHECK(scene.variable(99, 7) == 3);
    scene.draw(-1);
    CHECK(scene.frame() == settings_frame);
    for (int i = 0; i < 3; ++i) {
        CHECK(dc1_activate_config_control(scene, "init"));
        scene.draw(-1);
        CHECK(scene.frame() == normal);
        CHECK(!scene.handle_slider_touch(0, 670, 96));
        CHECK(scene.handle_dc2pc_back());
        scene.advance_to_next_text();
        scene.draw(-1);
        CHECK(scene.frame() == settings_frame);
    }

    CHECK(dc1_activate_config_control(scene, "init"));
    CHECK(dc1_activate_config_control(scene, "init1"));
    CHECK(dc1_has_config_control(scene, "init"));
    CHECK(scene.variable(99, 7) == 25);
    CHECK(scene.variable(99, 17) == synopsis_default);
    CHECK(scene.variable(100, 0) == 2);
    CHECK(scene.variable(97, 5) == 1);
    CHECK(scene.variable(98, 5) == 1);
    CHECK(scene.last_error().empty());
}

void dc1_config_confirmation_regressions(const fs::path& root) {
    struct Dialect {
        const char* name;
        uint16_t version;
        uint8_t label, background, control, jump, yes, no, prompt, assign, position, chip;
        int synopsis_default;
    };
    const Dialect dialects[] = {
        {"DCPC", 0x2163, 0x32, 0x2E, 0x4F, 0x3B, 0x40, 0x41, 0x44, 0x58, 0x50, 0x52, 1},
        {"DCWS", 0x656C, 0x38, 0x33, 0x52, 0x3D, 0x42, 0x43, 0x46, 0x5F, 0x53, 0x55, 0},
        {"DCSV", 0x636C, 0x38, 0x33, 0x52, 0x3D, 0x42, 0x43, 0x46, 0x5F, 0x53, 0x55, 0},
        {"DCAS", 0x4E69, 0x35, 0x30, 0x4F, 0x3A, 0x3F, 0x40, 0x43, 0x5C, 0x50, 0x52, 0},
    };
    for (const auto& dialect : dialects) {
        const auto data = root / dialect.name;
        write_image(data / "GRP/SYSTEM/config.crx", 64, 36);
        write_image(data / "GRP/SYSTEM/conchip.crx", 32, 32);
        write_image(data / "GRP/SYSTEM/messwin.crx", 576, 512, true);
        const bool dcpc = dialect.version == 0x2163;
        const int sheet = dcpc ? 4 : 11;
        const int panel_y = (dialect.version == 0x656C || dialect.version == 0x4E69) ? 376 : 384;
        Script ui;
        ui.bytes = {0, 0, 0, 0, uint8_t(dialect.version), uint8_t(dialect.version >> 8)};
        if (dcpc) {
            ui.bytes.insert(ui.bytes.end(), {0x25, 0, 0});
            ui.string(0x46, R"(system\messwin)");
        } else {
            ui.bytes.insert(ui.bytes.end(), {uint8_t(dialect.version == 0x4E69 ? 0x2A : 0x2D), 0});
            const std::string path = R"(system\messwin)";
            ui.bytes.insert(ui.bytes.end(), path.begin(), path.end());
            ui.bytes.push_back(0);
        }
        ui.bytes.insert(ui.bytes.end(), {0x04, 1, 0, 0x17, 0, 0});
        auto chip = [&](int x, int y, int sx, int sy, int w, int h, int state) {
            ui.words(dialect.position, uint16_t(x), uint16_t(y), uint16_t(x - sx), uint16_t(y - sy));
            ui.words(dialect.chip, uint16_t(w), uint16_t(h), uint16_t(sheet), uint16_t(state));
        };
        ui.words(dialect.control, 0, 0, 272, 128);
        ui.string(dialect.jump, "");
        chip(0, 0, 0, panel_y, 272, 128, dcpc ? 99 : 9);
        if (dcpc || dialect.version == 0x636C) {
            ui.words(dcpc ? 0x51 : 0x54, 8, 8, 135, dcpc ? 99 : 9);
        } else chip(8, 8, 0, 0, 0, 0, 9);
        for (int i = 0; i < 2; ++i) {
            const int y = 48 + i * 40;
            ui.words(dialect.control, 128, uint16_t(y), 272, uint16_t(y + 32));
            ui.string(dialect.jump, i == 0 ? ":y" : ":n");
            for (int state = 0; state < 3; ++state)
                chip(128, y, 272 + 144 * i, panel_y + state * 32, 144, 32,
                     state == 0 ? (dcpc ? 99 : 9) : state);
        }
        ui.bytes.insert(ui.bytes.end(), {0x17, 2, 0, 0x04, 2, 0, 0});
        write_file(data / "MES/start.mes", ui.bytes);
        Script option;
        option.bytes = {0, 0, 0, 0, uint8_t(dialect.version), uint8_t(dialect.version >> 8)};
        option.string(dialect.label, "menu2");
        option.string(dialect.background, R"(system\config)");
        option.string(uint8_t(dialect.background + 1), R"(system\conchip)");
        option.words(dialect.control, 400, 64, 520, 96);
        option.string(dialect.jump, "menu2");
        option.words(dialect.position, 410, 500, 31, 99);
        option.words(dialect.chip, 7, 0, 0, dcpc ? 5 : 20);
        option.words(dialect.position, 410, 80, 410, 80);
        option.words(dialect.chip, 24, 4, 1, dcpc ? 2 : 22);
        option.words(dialect.position, 410, 76, 410, 76);
        option.words(dialect.chip, 8, 16, 1, dcpc ? 6 : 23);
        option.words(dialect.control, 560, 440, 712, 472);
        option.string(dialect.jump, "init");
        option.bytes.insert(option.bytes.end(), {0x0A, 0, 0});
        option.string(dialect.label, "init");
        option.string(dialect.yes, "init1");
        option.string(dialect.no, "menu2");
        if (!dcpc) option.words(dialect.version == 0x4E69 ? 0x54 : 0x57, 300, 280, 0, 0);
        option.string(dialect.prompt, "Return Settings To Default?");
        option.string(dialect.label, "init1");
        option.words(dialect.assign, 99, 7, 25, 0);
        option.words(dialect.assign, 99, 17, uint16_t(dialect.synopsis_default), 0);
        option.string(dialect.jump, "menu2");
        write_file(data / "MES/OPTION.mes", option.bytes);
        dc4::configure_resources(data.string());
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(false);
        CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
        CHECK(scene.load_script((data / "MES/OPTION.mes").string()));
        scene.advance_to_next_text();
        std::cout << "Config confirmation " << dialect.name << '\n';
        dc1_check_config_confirmation(scene, dialect.synopsis_default, dcpc ? 200 : 280);
    }
    dc4::configure_resources("", "");
}

void dc1_game_config_confirmation(const fs::path& data, const std::string& overlay) {
    dc4::configure_resources(data.string(), overlay);
    dc4scene::SceneRunner scene(data.string());
    scene.set_animation_enabled(false);
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    CHECK(scene.load_script((data / "MES/OPTION.mes").string()));
    scene.advance_to_next_text();
    dc4::MesFile option;
    CHECK(option.load_file((data / "MES/OPTION.mes").string()));
    if (option.dialect == dc4::MesDialect::DCWS && !dc1_has_config_control(scene, "init")) {
        std::cout << "Winter Season OPTION.mes has no reset control\n";
        dc4::configure_resources("", "");
        return;
    }
    const bool dcpc = option.dialect == dc4::MesDialect::DCPC;
    dc1_check_config_confirmation(scene, dcpc ? 1 : 0, dcpc ? 200 : 280);
    dc4::configure_resources("", "");
}

void dcpc_game_startup(const fs::path& data, const std::string& overlay) {
    dc4::configure_resources(data.string(), overlay);
    dc4::set_language(overlay.empty() ? dc4::Language::Japanese : dc4::Language::Indonesian);
    dc4::VoiceArchive archive;
    dc4::AudioEngine mixer;
    mixer.set_user_volume(dc4::AudioGroup::Bgm, 0);
    mixer.set_user_volume(dc4::AudioGroup::Se, 0);
    std::string error;
    if (!archive.open(dc4::resolve_asset((data / "VOICE.DAT").string()), &error))
        throw std::runtime_error(error);

    dc4scene::SceneRunner scene(data.string());
    scene.set_audio(&mixer, &archive);
    scene.set_use_system_menu(false);
    scene.set_animation_enabled(true);
    constexpr const char* title_voice = "VOICE\\SYSTEM\\NEM\\SYSTEM01_N02.pcm";
    int title_voice_requests = 0;
    scene.set_observer([&](const dc4::MesCommand& raw, const std::string&) {
        const auto command = dc4::mes_engine_command(raw);
        if (command.opcode() == dc4::Opcode::VOICE && command.str == title_voice) ++title_voice_requests;
    });
    CHECK(scene.load_sheets((data / "MES/start.mes").string()));
    CHECK(scene.load_ui_script((data / "MES/start.mes").string()));
    if (!scene.load_script((data / "MES/start.mes").string())) {
        throw std::runtime_error(scene.last_error());
    }

    const size_t frames = dc4::AudioEngine::kOutputRate / 4;
    std::vector<int16_t> output(frames * 2);
    bool title_voice_mixed = false;
    auto tick = [&] {
        const bool mixing_title = mixer.voice_playing() && title_voice_requests > 0;
        if (mixing_title) CHECK(scene.variable(99, 249) == 0);
        mixer.render_pcm(output.data(), frames);
        if (mixing_title && std::any_of(output.begin(), output.end(), [](int16_t sample) { return sample != 0; }))
            title_voice_mixed = true;
        scene.update(250);
        if (!scene.waiting_for_time()) scene.advance_to_next_text();
        if (!scene.last_error().empty()) throw std::runtime_error(scene.last_error());
    };
    for (int i = 0; i < 120 && scene.pending_movie().empty() && !scene.scene_ended(); ++i) {
        tick();
    }
    if (scene.pending_movie() != "op.mpg") {
        throw std::runtime_error("D.C.P.C. startup did not queue OP.MPG");
    }
    CHECK(title_voice_requests == 0);
    CHECK(scene.current_line().empty());
    dc4::MoviePlayer opening;
    if (!opening.open(data.string(), scene.pending_movie(), nullptr, &error)) {
        throw std::runtime_error(error);
    }
    opening.update(250);
    CHECK(opening.decoded_frames() > 0);
    if (overlay.empty()) {
        for (int i = 0; i < 960 && !opening.finished(); ++i) opening.update(250);
        CHECK(opening.finished());
    } else {
        CHECK(!opening.finished());
    }
    opening.close();
    scene.finish_movie();
    const auto* voice = archive.find(title_voice);
    CHECK(voice);
    if (voice) {
        std::vector<uint8_t> bytes;
        std::vector<int16_t> samples;
        uint32_t rate = 0;
        uint16_t channels = 0;
        CHECK(archive.read_entry(*voice, &bytes, &error));
        CHECK(dc4::decode_xpcm_pcm(bytes.data(), bytes.size(), &samples, &rate, &channels));
        CHECK(!samples.empty() && rate == 44100 && channels == 1);
    }

    auto has_control = [&](const std::string& action) {
        for (int y = 0; y < dc4scene::kScreenH; y += 12) {
            for (int x = 160; x < 1120; x += 12) {
                const auto* hit = scene.hit_test(x, y);
                if (hit && *hit == action) return true;
            }
        }
        return false;
    };
    for (int i = 0; i < 60 && !has_control("start") && scene.pending_movie().empty(); ++i) tick();
    CHECK(has_control("start"));
    CHECK(has_control("load"));
    CHECK(title_voice_requests == 1);
    CHECK(title_voice_mixed);
    CHECK(scene.pending_movie().empty());
    CHECK(!scene.replay_voice());

    auto open_config = [&] {
        if (!scene.open_dcpc_config()) throw std::runtime_error("Cannot open D.C.P.C. Config");
        for (int i = 0; i < 100 && !has_control("return"); ++i) tick();
        if (!scene.dcpc_config_active() || !has_control("return"))
            throw std::runtime_error("D.C.P.C. Config did not show its Return control");
    };
    open_config();
    CHECK(scene.variable(99, 7) == 25);
    CHECK(scene.handle_slider_touch(0, 1028, 96));
    CHECK(scene.handle_slider_touch(2, 845, 96));
    CHECK(scene.handle_slider_touch(1, 845, 96));
    CHECK(scene.variable(99, 7) == 0);
    CHECK(scene.handle_dc2pc_back());
    for (int i = 0; i < 100 && !has_control("start"); ++i) tick();
    CHECK(has_control("start"));
    CHECK(scene.variable(99, 7) == 0);
    CHECK(scene.pending_movie().empty());

    if (!scene.jump_to_label("start")) throw std::runtime_error("D.C.P.C. Start label missing");
    scene.advance_to_next_text();
    CHECK(scene.last_error().empty());
    for (int i = 0; i < 100 && scene.current_line().empty(); ++i) tick();
    CHECK(!scene.current_line().empty());
    CHECK(dc4::save_lower(scene.script_name()) != "main.mes");

    const auto first_line = scene.current_line();
    scene.advance_to_next_text();
    for (int i = 0; i < 100 && scene.current_line().empty(); ++i) tick();
    const auto latest_line = scene.current_line();
    const auto latest_pos = scene.script_position();
    CHECK(!latest_line.empty() && latest_line != first_line);
    CHECK(scene.browse_dialogue(-1) && scene.reviewing_dialogue());
    CHECK(scene.displayed_line() == first_line);
    CHECK(scene.browse_dialogue(1) && !scene.reviewing_dialogue());
    CHECK(scene.displayed_line() == latest_line);
    CHECK(scene.set_sidebar_visible(true));
    CHECK(scene.sidebar_visible() && has_control(":option"));
    CHECK(has_control(":ds") && has_control(":dl"));
    CHECK(scene.set_sidebar_visible(false));

    open_config();
    CHECK(scene.handle_slider_touch(0, 1028, 96));
    CHECK(scene.handle_slider_touch(1, 1028, 96));
    CHECK(scene.variable(99, 7) == 30);
    CHECK(scene.jump_to_label("return"));
    for (int i = 0; i < 100 && scene.dcpc_config_active(); ++i) tick();
    CHECK(!scene.dcpc_config_active());
    CHECK(scene.variable(99, 7) == 30);
    CHECK(scene.current_line() == latest_line && scene.script_position() == latest_pos);
    CHECK(scene.browse_dialogue(-1) && scene.displayed_line() == first_line);
}

void dc3_identity_and_save_regressions(const fs::path& root) {
    auto make_dc3_script = [](uint16_t version, uint8_t text_op, const std::string& line) {
        std::vector<uint8_t> bytes = {0, 0, 0, 0, uint8_t(version & 0xFF), uint8_t(version >> 8), 0};
        bytes.push_back(text_op);
        for (unsigned char ch : line) bytes.push_back(uint8_t(ch - 0x20));
        bytes.push_back(0);
        return bytes;
    };
    auto make_dc3pp_script = [](const std::string& line) {
        // 1 label entry: offset=6 (after 3-byte version + 3-byte 0x03 marker), id=0
        std::vector<uint8_t> bytes = {
            1, 0, 0, 0,           // label count = 1
            6, 0, 0, 0,           // labels[0].offset = 6
            0, 0,                 // labels[0].id = 0
            0x72, 0x98, 0x00,     // version = 0x009872 (offset 0..2)
            0x03, 0x00, 0x00,     // dialogue marker id=0 (offset 3..5)
            0x50                  // dialogue text (offset 6..)
        };
        for (unsigned char ch : line) bytes.push_back(uint8_t(ch - 0x20));
        bytes.push_back(0);
        bytes.push_back(0x07); bytes.push_back(0); bytes.push_back(0); // wait
        return bytes;
    };
    const auto pp_data = root / "dc3pp";
    const auto wy_data = root / "dc3wy";
    const auto dd_data = root / "dc3dd";
    write_file(pp_data / "MES/main.mes", make_dc3pp_script("PLATINUM_1"));
    write_file(wy_data / "MES/main.mes", make_dc3_script(0xA09F, 0x62, "WITH_YOU_1"));
    write_file(dd_data / "MES/main.mes", make_dc3_script(0xA5A8, 0x66, "DREAM_DAYS_1"));
    CHECK(dc4::is_dc3pp_game(pp_data.string()) && !dc4::is_dc3wy_game(pp_data.string()) && !dc4::is_dc3dd_game(pp_data.string()));
    CHECK(dc4::is_dc3wy_game(wy_data.string()) && !dc4::is_dc3dd_game(wy_data.string()) && !dc4::is_dc3pp_game(wy_data.string()));
    CHECK(dc4::is_dc3dd_game(dd_data.string()) && !dc4::is_dc3wy_game(dd_data.string()) && !dc4::is_dc3pp_game(dd_data.string()));

    // Cross-edition script isolation + native PC 0x3FE1 .dat + .dat.arisa round trip
    {
        dc4scene::SceneRunner pp(pp_data.string());
        CHECK(!pp.load_script((wy_data / "MES/main.mes").string()));
        CHECK(!pp.load_script((dd_data / "MES/main.mes").string()));
        CHECK(pp.load_script((pp_data / "MES/main.mes").string()));
        CHECK(pp.advance_to_next_text() && pp.current_line() == "PLATINUM_1");
        fs::create_directories(pp_data / "saves");
        const auto save_path = pp_data / "saves/DC3PP04.dat";
        CHECK(!pp.save_state((pp_data / "saves/DC3WY03.dat").string()));
        CHECK(pp.save_state(save_path.string()));
        CHECK(fs::file_size(save_path) == 0x3FE0);
        CHECK(fs::is_regular_file(pp_data / "saves/DC3PP04.dat.arisa"));
        CHECK(fs::is_regular_file(pp_data / "saves/DC3PP03.dat"));
        CHECK(fs::is_regular_file(pp_data / "saves/DC3PP03.dat.arisa"));
        dc4scene::SceneRunner pp_reload(pp_data.string());
        CHECK(pp_reload.load_state(save_path.string()));
        CHECK(pp_reload.current_line() == "PLATINUM_1");
        // Also verify pure PC .dat load without .dat.arisa companion preserves DC3PP settings
        fs::remove(pp_data / "saves/DC3PP04.dat.arisa");
        dc4scene::SceneRunner pp_pc_reload(pp_data.string());
        CHECK(pp_pc_reload.load_script((pp_data / "MES/main.mes").string()));
        CHECK(pp_pc_reload.variable(99, 28) == 0 && pp_pc_reload.dalsegno_playback().wait_for_voice);
        pp_pc_reload.set_variable(99, 9, 17);
        pp_pc_reload.set_variable(100, 56, 3);
        CHECK(pp_pc_reload.load_state(save_path.string()));
        CHECK(pp_pc_reload.current_line() == "PLATINUM_1");
        CHECK(pp_pc_reload.variable(99, 9) == 17);
        CHECK(pp_pc_reload.variable(100, 56) == 3);

        // Verify DC3PP bank 203 32-bit storage preserves Music Mode scroll (var 99,246 -> 203,80 -> 99,246)
        pp_pc_reload.set_variable(203, 80, 66);
        pp_pc_reload.set_variable(203, 84, 79);
        CHECK(pp_pc_reload.variable(203, 80) == 66);
        CHECK(pp_pc_reload.variable(203, 84) == 79);

        // Verify zeroed-sliders legacy DC3PP profile recovers default slider values on load
        for (int idx : {7, 8, 9, 11, 12, 26, 27, 29}) pp_pc_reload.set_variable(99, idx, 0);
        CHECK(pp_pc_reload.save_dalsegno_profile((pp_data / "saves").string()));
        dc4scene::SceneRunner pp_prof_reload(pp_data.string());
        CHECK(pp_prof_reload.load_script((pp_data / "MES/main.mes").string()));
        CHECK(pp_prof_reload.load_dalsegno_profile((pp_data / "saves/system-profile.dat").string()));
        CHECK(pp_prof_reload.variable(99, 9) == 29 && pp_prof_reload.variable(99, 7) == 24);
        CHECK(pp_prof_reload.variable(99, 11) == 10 && pp_prof_reload.variable(99, 26) == 8);

        // Verify DC3PP 0x0E(2,0) fade-to-black followed by BG + 0x0E(17,1) wipe clears black state
        write_image(pp_data / "GRP/BG/bright.CRX", 64, 36);
        std::vector<uint8_t> wipe_script = {
            0, 0, 0, 0,
            0x72, 0x98, 0x00,
            0x0E, 2, 0,
            0x0E, 32, 0,
            0x2C, 1, 'B','G','\\','b','r','i','g','h','t', 0,
            0x34, 'B','G','\\','b','r','i','g','h','t', 0,
            0x0E, 17, 1,
            0x50
        };
        for (unsigned char ch : std::string("AFTER_WIPE")) wipe_script.push_back(uint8_t(ch - 0x20));
        wipe_script.insert(wipe_script.end(), {0, 0x07, 0, 0, 0});
        write_file(pp_data / "MES/wipe_check.mes", wipe_script);
        dc4scene::SceneRunner pp_wipe(pp_data.string());
        pp_wipe.set_animation_enabled(true);
        CHECK(pp_wipe.load_script((pp_data / "MES/wipe_check.mes").string()));
        CHECK(!pp_wipe.advance_to_next_text());
        CHECK(pp_wipe.waiting_for_time());
        pp_wipe.update(5000);
        CHECK(!pp_wipe.advance_to_next_text());
        CHECK(pp_wipe.waiting_for_time());
        pp_wipe.update(5000);
        CHECK(pp_wipe.advance_to_next_text() && pp_wipe.current_line() == "AFTER_WIPE");
        pp_wipe.draw(-1);
        const auto& f = pp_wipe.frame();
        const size_t px = (size_t(100) * dc4scene::kScreenW + 100) * 4;
        CHECK(f[px] > 100 || f[px + 1] > 30 || f[px + 2] > 100);
    }
    {
        dc4scene::SceneRunner wy(wy_data.string());
        CHECK(!wy.load_script((dd_data / "MES/main.mes").string()));
        CHECK(wy.load_script((wy_data / "MES/main.mes").string()));
        CHECK(wy.advance_to_next_text() && wy.current_line() == "WITH_YOU_1");
        fs::create_directories(wy_data / "saves");
        const auto save_path = wy_data / "saves/DC3WY03.dat";
        CHECK(!wy.save_state((wy_data / "saves/DC3DD03.dat").string()));
        CHECK(wy.save_state(save_path.string()));
        CHECK(fs::is_regular_file(wy_data / "saves/DC3WY00.dat"));
        dc4scene::SceneRunner wy_reload(wy_data.string());
        CHECK(wy_reload.load_state(save_path.string()));
        CHECK(wy_reload.current_line() == "WITH_YOU_1");

        // Verify DC3WY system.dat shifted offsets (+0x78=190, +0x7C=203 master on, +0x80=225 master vol)
        auto write_u32 = [](std::vector<uint8_t>& buf, size_t at, uint32_t v) {
            for (int i = 0; i < 4; ++i) buf[at + i] = uint8_t(v >> (8 * i));
        };
        std::vector<uint8_t> sys(0x4D20, 0);
        write_u32(sys, 0x78, 0);   // var(99, 190) = 0 (must NOT mute Master!)
        write_u32(sys, 0x7C, 1);   // var(99, 203) = 1 (Master enabled)
        write_u32(sys, 0x80, 88);  // var(99, 225) = 88 (Master volume)
        write_u32(sys, 0x94, 1);   // var(99, 200) = 1 (Movie enabled)
        write_u32(sys, 0x98, 5);   // var(99, 194) = 5 (Mouse gesture)
        write_u32(sys, 0x158, 7);  // var(99, 199) = 7
        const auto sys_path = wy_data / "saves/system.dat";
        write_file(sys_path, sys);
        CHECK(wy_reload.load_dalsegno_system(sys_path.string()));
        CHECK(wy_reload.variable(99, 190) == 0);
        CHECK(wy_reload.variable(99, 203) == 1);
        CHECK(wy_reload.variable(99, 225) == 88);
        CHECK(wy_reload.variable(99, 200) == 1);
        CHECK(wy_reload.variable(99, 194) == 5);
        CHECK(wy_reload.variable(99, 199) == 7);
        CHECK(wy_reload.save_dalsegno_profile((wy_data / "saves").string()));
        std::ifstream saved_in(sys_path, std::ios::binary);
        std::vector<uint8_t> saved(0x4D20, 0);
        saved_in.read(reinterpret_cast<char*>(saved.data()), saved.size());
        auto read_u32 = [](const std::vector<uint8_t>& buf, size_t at) {
            return uint32_t(buf[at]) | (uint32_t(buf[at+1]) << 8) | (uint32_t(buf[at+2]) << 16) | (uint32_t(buf[at+3]) << 24);
        };
        CHECK(read_u32(saved, 0x78) == 0 && read_u32(saved, 0x7C) == 1 && read_u32(saved, 0x80) == 88);
        CHECK(read_u32(saved, 0x94) == 1 && read_u32(saved, 0x98) == 5 && read_u32(saved, 0x158) == 7);
    }
    {
        dc4scene::SceneRunner dd(dd_data.string());
        CHECK(!dd.load_script((wy_data / "MES/main.mes").string()));
        CHECK(dd.load_script((dd_data / "MES/main.mes").string()));
        CHECK(dd.advance_to_next_text() && dd.current_line() == "DREAM_DAYS_1");
        fs::create_directories(dd_data / "saves");
        const auto save_path = dd_data / "saves/DC3DD03.dat";
        CHECK(!dd.save_state((dd_data / "saves/DC3WY03.dat").string()));
        CHECK(dd.save_state(save_path.string()));
        CHECK(fs::is_regular_file(dd_data / "saves/DC3DD00.dat"));
        dc4scene::SceneRunner dd_reload(dd_data.string());
        CHECK(dd_reload.load_state(save_path.string()));
        CHECK(dd_reload.current_line() == "DREAM_DAYS_1");
    }
}

void dc1_fandisk_native_save_regressions(const fs::path& root) {
    struct Spec {
        const char* name;
        uint16_t version;
        const char* prefix;
        uint16_t voice_index;
    };
    const auto build_script = [](uint16_t version, const std::string& bg_name) {
        std::vector<uint8_t> code{uint8_t(version & 0xFF), uint8_t(version >> 8)};
        std::vector<uint32_t> labels;
        auto push_str = [&](uint8_t op, const std::string& value) {
            code.push_back(op);
            code.insert(code.end(), value.begin(), value.end());
            code.push_back(0);
        };
        auto push_enc = [&](uint8_t op, const std::string& value) {
            code.push_back(op);
            for (unsigned char ch : value) code.push_back(uint8_t(ch - 0x20));
            code.push_back(0);
        };
        push_str(0x33, bg_name);
        // DCSV-style autoload checkpoint (0x1A + companion 0x3D "autoload") must not loop.
        push_str(0x38, "autoload");
        code.push_back(0x04); code.push_back(0); code.push_back(0);
        labels.push_back(uint32_t(code.size()));
        code.push_back(0x1A); code.push_back(1); code.push_back(0);
        push_str(0x3D, "autoload");
        // Label 1: dialogue checkpoint with bare "n" speaker (DCWS Indonesian patch format)
        code.push_back(0x03); code.push_back(1); code.push_back(0);
        labels.push_back(uint32_t(code.size()));
        push_enc(0x4E, "n");
        push_enc(0x4F, "HELLO_DC1FD");
        code.push_back(0x07); code.push_back(0); code.push_back(0);
        // Label 2: choice checkpoint
        code.push_back(0x04); code.push_back(2); code.push_back(0);
        labels.push_back(uint32_t(code.size()));
        code.push_back(0x08); code.push_back(1); code.push_back(0);
        push_str(0x47, "opt1");
        push_enc(0x50, "FIRST_OPT");
        push_str(0x47, "opt2");
        push_enc(0x50, "SECOND_OPT");
        code.push_back(0x09); code.push_back(0); code.push_back(0);
        push_str(0x38, "opt1");
        code.push_back(0x03); code.push_back(3); code.push_back(0);
        labels.push_back(uint32_t(code.size()));
        push_enc(0x4F, "BRANCH_ONE");
        code.push_back(0x07); code.push_back(0); code.push_back(0);
        push_str(0x38, "opt2");
        code.push_back(0x03); code.push_back(4); code.push_back(0);
        labels.push_back(uint32_t(code.size()));
        push_enc(0x4F, "BRANCH_TWO");
        code.push_back(0x07); code.push_back(0); code.push_back(0);
        code.push_back(0x00); code.push_back(0); code.push_back(0);

        std::vector<uint8_t> file;
        auto push_u32 = [&](uint32_t v) {
            for (int i = 0; i < 4; ++i) file.push_back(uint8_t(v >> (i * 8)));
        };
        push_u32(uint32_t(labels.size()));
        for (uint32_t off : labels) push_u32(off);
        file.insert(file.end(), code.begin(), code.end());
        return file;
    };

    for (const Spec& spec : {Spec{"dcws", dc4::kDcwsMesVersion, "DCWS", 10},
                             Spec{"dcsv", dc4::kDcsvMesVersion, "DCSV", 85}}) {
        const fs::path data = root / spec.name / "AdvData";
        const fs::path saves = data / "SaveData";
        fs::create_directories(saves);
        write_image(data / "GRP/BG/testbg.CRX", 800, 600);
        const auto story_bytes = build_script(spec.version, "BG\\testbg");
        write_file(data / "MES/main.mes", story_bytes);
        write_file(data / "MES/story01.mes", story_bytes);

        // system01.dat (0x714 bytes) with custom given name + system voice.
        std::vector<uint8_t> sys01(0x714, 0);
        const std::string custom_name = "TestMC";
        std::copy(custom_name.begin(), custom_name.end(), sys01.begin() + 0x5C);
        sys01[0x70 + spec.voice_index] = 4;
        write_file(saves / "system01.dat", sys01);

        dc4scene::SceneRunner runner(data.string());
        CHECK(runner.load_script((data / "MES/story01.mes").string()));
        runner.load_dcpc_given_name(saves.string());
        runner.load_dcpc_system_voice(saves.string());
        CHECK(runner.dcpc_given_name() == custom_name);
        CHECK(runner.variable(100, spec.voice_index) == 4);

        CHECK(runner.advance_to_next_text());
        CHECK(runner.speaker() == custom_name && runner.current_line() == "HELLO_DC1FD");
        runner.set_variable(1, 5, 42);
        if (spec.version == dc4::kDcsvMesVersion) {
            runner.set_variable(9, 0, 7);
            runner.set_variable(9, 1, 26);
            runner.set_variable(9, 2, 1);
        } else {
            runner.set_variable(5, 10, 3);
            runner.set_variable(6, 10, 12);
            runner.set_variable(6, 11, 24);
        }

        const fs::path slot1 = saves / (std::string(spec.prefix) + "02.dat");
        const fs::path companion1 = saves / (std::string(spec.prefix) + "02.dat.arisa");
        const fs::path latest = saves / (std::string(spec.prefix) + "01.dat");
        const fs::path latest_companion = saves / (std::string(spec.prefix) + "01.dat.arisa");
        CHECK(runner.save_state(slot1.string(), 3));
        CHECK(fs::is_regular_file(slot1) && fs::file_size(slot1) == 0x292C);
        CHECK(fs::is_regular_file(companion1));
        CHECK(fs::is_regular_file(latest) && fs::file_size(latest) == 0x292C);
        CHECK(fs::is_regular_file(latest_companion));

        const bool is_dcsv = spec.version == 0x636C;
        const auto meta = dc4scene::read_dcpc_save_metadata(slot1.string());
        CHECK(meta.character_icon == 3);
        CHECK(!meta.timestamp.empty());
        CHECK(meta.story_date == (is_dcsv ? u"７月２６日（月）" : u"１２月２４"));

        // Verify DCSV ms_h_0702_01 script-date parsing (1c 1, 0) and confirm dialog (0x42/0x43/0x57/0x46).
        if (is_dcsv) {
            // Code offsets: 0..1 ver, 2..4 1c 01 00, 5..13 33 "bg\test\0", 14..16 03 00 00 -> table_pc = 17.
            Script date_script;
            date_script.bytes = {1, 0, 0, 0, 17, 0, 0, 0, uint8_t(spec.version & 0xFF), uint8_t(spec.version >> 8)};
            date_script.bytes.insert(date_script.bytes.end(), {0x1C, 0x01, 0x00});
            date_script.bytes.insert(date_script.bytes.end(), {0x33, 'b', 'g', '\\', 't', 'e', 's', 't', 0});
            date_script.bytes.insert(date_script.bytes.end(), {0x03, 0, 0});
            const auto push_line = [&](const char* txt) {
                date_script.bytes.push_back(0x4F);
                for (const char* p = txt; *p; ++p) date_script.bytes.push_back(uint8_t(uint8_t(*p) - 0x20));
                date_script.bytes.push_back(0);
            };
            push_line("DCSV_DATE_LINE");
            date_script.bytes.insert(date_script.bytes.end(), {0x07, 0, 0, 0, 0, 0});
            const fs::path dcsv_dated = data / "MES/ms_h_0702_01.mes";
            write_file(dcsv_dated, date_script.bytes);

            dc4scene::SceneRunner dated(data.string());
            CHECK(dated.load_script(dcsv_dated.string()));
            CHECK(dated.advance_to_next_text());
            CHECK(dated.variable(9, 0) == 7 && dated.variable(9, 1) == 2 && dated.variable(9, 2) == 2);
            const fs::path dated_slot = saves / "DCSV04.dat";
            CHECK(dated.save_state(dated_slot.string(), 0));
            const auto dated_meta = dc4scene::read_dcpc_save_metadata(dated_slot.string());
            CHECK(dated_meta.story_date == u"７月２日（火）");

            // Confirm prompt (0x42/0x43/0x57/0x46) opens Yes/No buttons pointing to targets.
            Script confirm_script;
            confirm_script.bytes = {0, 0, 0, 0, uint8_t(spec.version & 0xFF), uint8_t(spec.version >> 8)};
            confirm_script.string(0x42, "yes_lbl");
            confirm_script.string(0x43, "no_lbl");
            confirm_script.words(0x57, 240, 180, 0, 0);
            confirm_script.string(0x46, "Confirm?");
            confirm_script.string(0x38, "yes_lbl");
            confirm_script.bytes.insert(confirm_script.bytes.end(), {0, 0, 0});
            confirm_script.string(0x38, "no_lbl");
            confirm_script.bytes.insert(confirm_script.bytes.end(), {0, 0, 0});
            const fs::path confirm_path = data / "MES/confirm_test.mes";
            write_file(confirm_path, confirm_script.bytes);
            dc4scene::SceneRunner conf(data.string());
            CHECK(conf.load_script(confirm_path.string()));
            CHECK(!conf.advance_to_next_text());
            const auto* yes_hit = conf.hit_test(160 + int(std::lround((240 + 50) * 1.2)),
                                                int(std::lround((180 + 96) * 1.2)));
            const auto* no_hit = conf.hit_test(160 + int(std::lround((240 + 190) * 1.2)),
                                               int(std::lround((180 + 96) * 1.2)));
            CHECK(yes_hit && *yes_hit == "yes_lbl");
            CHECK(no_hit && *no_hit == "no_lbl");
        }

        // Reload WITH .dat.arisa companion.
        dc4scene::SceneRunner with_companion(data.string());
        CHECK(with_companion.load_script((data / "MES/main.mes").string()));
        CHECK(with_companion.load_state(slot1.string()));
        CHECK(with_companion.current_line() == "HELLO_DC1FD" && with_companion.variable(1, 5) == 42);

        // Delete .dat.arisa and reload PURE PC 0x292C .dat.
        fs::remove(companion1);
        dc4scene::SceneRunner pure_pc(data.string());
        CHECK(pure_pc.load_script((data / "MES/main.mes").string()));
        pure_pc.load_dcpc_given_name(saves.string());
        CHECK(pure_pc.load_state(slot1.string()));
        CHECK(pure_pc.speaker() == custom_name && pure_pc.current_line() == "HELLO_DC1FD");
        CHECK(pure_pc.variable(1, 5) == 42);

        // Advance to choice, save pure PC + companion, delete companion, reload at choice.
        CHECK(!pure_pc.advance_to_next_text());
        CHECK(pure_pc.waiting_for_choice() && pure_pc.choices().size() == 2);
        const fs::path slot2 = saves / (std::string(spec.prefix) + "03.dat");
        CHECK(pure_pc.save_state(slot2.string(), 5));
        CHECK(fs::file_size(slot2) == 0x292C);
        fs::remove(saves / (std::string(spec.prefix) + "03.dat.arisa"));
        dc4scene::SceneRunner choice_pc(data.string());
        CHECK(choice_pc.load_script((data / "MES/main.mes").string()));
        CHECK(choice_pc.load_state(slot2.string()));
        CHECK(choice_pc.waiting_for_choice() && choice_pc.choices().size() == 2);
        CHECK(choice_pc.choose(1) && choice_pc.advance_to_next_text());
        CHECK(choice_pc.current_line() == "BRANCH_TWO");
    }
}

int main(int argc, char** argv) {
    try {
        const fs::path root = fs::current_path() / "scene-test-data" /
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        if (argc > 1 && std::string(argv[1]) == "--dc1-config") {
            dc1_config_confirmation_regressions(root / "dc1-config");
            if (argc > 2) dc1_game_config_confirmation(argv[2], argc > 3 ? argv[3] : "");
            std::cout << (failures ? "D.C. config confirmation FAILED\n" : "D.C. config confirmation passed\n");
            return failures ? 1 : 0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dcpc-startup") {
            dcpc_game_startup(argv[2], argc > 3 ? argv[3] : "");
            std::cout << (failures ? "D.C.P.C. startup FAILED\n" : "D.C.P.C. startup passed\n");
            return failures ? 1 : 0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dalsegno-native-save") {
            dalsegno_native_save_regressions(argv[2]);
            std::cout<<(failures?"Dal Segno native saves FAILED\n":"Dal Segno native saves passed\n");
            return failures?1:0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dalsegno-music") {
            dalsegno_music_regressions(argv[2]);
            std::cout << (failures ? "Dal Segno music FAILED\n" : "Dal Segno music passed\n");
            return failures ? 1 : 0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dalsegno-extras") {
            dalsegno_extras_regressions(argv[2], argc > 3 ? argv[3] : "");
            std::cout << (failures ? "Dal Segno Extras FAILED\n" : "Dal Segno Extras passed\n");
            return failures ? 1 : 0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dalsegno-transitions") {
            dalsegno_transition_regressions(argv[2]);
            return failures ? 1 : 0;
        }
        if (argc > 2 && std::string(argv[1]) == "--dalsegno") {
            dalsegno_transition_regressions(argv[2]);
            dalsegno_game_regressions(argv[2]);
            std::cout << (failures ? "Dal Segno regressions FAILED\n" : "Dal Segno regressions passed\n");
            return failures ? 1 : 0;
        }
        if (argc > 1 && std::string(argv[1]) == "--dc4-sprites") {
            dc4_sprite_priority_regressions(root);
            dc4_implicit_sprite_pivot_regressions(root);
            dc4_cutin_visibility_regressions(root);
            std::cout << (failures ? "DC4 sprite regressions FAILED\n" : "DC4 sprite regressions passed\n");
            return failures ? 1 : 0;
        }
        fixture_round_trip(root); graphics_and_text_regressions(root); chip_regressions(root); animation_regressions(root); memory_snapshot_regressions(root); font_regression();
        dalsegno_identity_regressions(root);
        dc3_identity_and_save_regressions(root);
        dalsegno_character_overlays(root);
        dialogue_size_regressions(root);
        dc2pc_dialogue_regressions(root);native_save_regressions(root);native_sprite_placement_regressions(root);
        choice_slot_regressions(root/"choice-slots");
        dc4_sprite_priority_regressions(root);
        dc4_implicit_sprite_pivot_regressions(root);
        dc4_cutin_visibility_regressions(root);
        dc2dm_scene_regressions(root);
        dcpc_startup_regressions(root / "dcpc");
        dcpc_given_name_regression(root / "dcpc-name");
        dcpc_replay_progress_regression(root / "dcpc-replay-progress");
        dcpc_route_clear_regression(root / "dcpc-route-clear");
        dcpc_replay_page_regression(root / "dcpc-replay-page");
        dc1_fandisk_replay_page_regression(root / "dc1-fandisk-replay-pages");
        dcpc_native_choice_regression(root / "dcpc-native-choice");
        dcpc_map_save_regression(root / "dcpc-map");
        dcpc_dialogue_history_regression(root / "dcpc-dialogue-history");
        dcpc_title_transition_regression(root / "dcpc-title-transition");
        dcpc_petal_regression(root / "dcpc-petals");
        dcpc_config_panel_regression(root / "dcpc-config-panel");
        dc1_config_confirmation_regressions(root / "dc1-config");
        dc1_fandisk_native_save_regressions(root / "dc1-fandisk-saves");
        sakuramusubi_text_regressions(root);
        if (const char* data = std::getenv("DC2DM_DATA")) dc2dm_game_regressions(data, root);
        if (argc > 1) game_round_trip(argv[1], root);
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; ++failures; }
    std::cout << (failures ? "Scene regressions FAILED\n" : "Scene regressions passed\n");
    return failures ? 1 : 0;
}
